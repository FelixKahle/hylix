// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The owning, growable expression, `LinExpr`, and what a node holds for a `LinExpr` lvalue, `LinExprView`.
///
/// `LinExpr` is the expression a program builds term by term: a vector of terms and a constant, which grows by
/// appending, merges nothing until asked, and is a range of its terms. It is a sink, since it receives terms, and an
/// expression, since it appends them. An expression appended to a `LinExpr` reads it as it stood before the call,
/// whatever it is: `e += e` doubles `e`, `e += sum(e)` adds `e`'s terms once, and `e = e + x` appends `x` in place.
///
/// The file uses `linear_expression.h`, `nodes.h`, `term.h`, `term_sink.h`, the leaves, `attributes.h`,
/// `typed_index.h`, `number.h` and `printing.h` of the library, and Abseil's checks and printing. The operators, `sum`,
/// `dot`, the constraints and the model use it.

#ifndef HYLIX_EXPRESSION_LIN_EXPR_H_F615C4CF_D087_45AA_8054_B85461D871E8
#define HYLIX_EXPRESSION_LIN_EXPR_H_F615C4CF_D087_45AA_8054_B85461D871E8

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/expression/expression_text.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    class LinExpr;

    /// What a node holds for a `LinExpr` lvalue: a view that appends the `LinExpr` as it stands when appended.
    ///
    /// A copy of a `LinExpr` would cost a pass over its terms and an allocation, so `x + e` holds a view of `e`. The
    /// view reads; it is copyable, one pointer wide.
    ///
    /// @invariant It points to a `LinExpr` that the caller owns and that outlives every use of the view; the
    ///     `LinExpr` may grow and change between uses, and each use appends it as it then stands. The pointer is
    ///     never null, since it is taken from a reference.
    class LinExprView
    {
    public:
        /// The view of `expression`.
        ///
        /// @param expression The expression to view, which must outlive every use of the view.
        explicit LinExprView(const LinExpr& expression HYLIX_LIFETIME_BOUND)
            : expression_(std::addressof(expression))
        {
            // Taken from a reference, the pointer is never null, so there is nothing to check.
        }

        /// Whether the view views `expression`.
        ///
        /// @param expression The expression asked about.
        /// @return `true` where the view points to `expression` itself, not to an equal one.
        [[nodiscard]] bool is_view_of(const LinExpr& expression) const
        {
            return expression_ == std::addressof(expression);
        }

        /// Appends `scale` times the viewed expression, as it now stands, to `sink`.
        ///
        /// It reads as `LinExpr::append_to` reads, so `sink` may be the viewed expression itself.
        ///
        /// @tparam Sink The sink the expression is appended to.
        /// @param sink The sink the expression is appended to.
        /// @param scale The factor the expression is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, double scale) const;

    private:
        /// The viewed expression; never null.
        const LinExpr* expression_;
    };

    /// The owning, growable linear expression: a vector of terms and a constant.
    ///
    /// Appending a term is `O(1)` amortised and merges nothing, so a variable may stand in several terms; the model
    /// merges when it takes a row, and `canonicalize` merges here. It is a sink and an expression, and a read-only,
    /// contiguous and sized range of its terms. It has no `==` that answers `bool`, and does not hash. It prints as
    /// `2 variable 0 - variable 1 + 5`: each term as a `Term` prints, every term after the first and a non-zero
    /// constant joined by the sign of their number, so a coefficient of 1 or -1 is not written, and `0` where it is
    /// empty and its constant is zero. Copyable
    /// and movable.
    ///
    /// An expression appended to it, by its constructor, `=`, `+=` or `-=`, is read as the `LinExpr` stood before the
    /// call, whatever the expression reads: `e += e` doubles `e`, `e += 2 * e - e` doubles it too, `e += sum(e)` adds
    /// its terms once, and `e = x + e` puts `x` before `e`'s terms. An expression that holds only values is appended
    /// straight onto the terms; any other is appended into a second, private buffer first and moved onto the end, so
    /// that nothing it reads changes while it reads. That buffer keeps its capacity, so neither path allocates once
    /// the buffers have grown. A moved-from `LinExpr` is empty.
    ///
    /// A `LinExpr` that was ever appended to through the second buffer keeps it, as large as the largest expression
    /// staged, until it is destroyed; a copy does not copy it. A vector of rows built so holds two buffers per row.
    ///
    /// @invariant Every coefficient and the constant are finite.
    class LinExpr
    {
    public:
        /// The empty expression: no term, and the constant zero.
        LinExpr() = default;

        /// A copy of `other`'s terms and constant.
        ///
        /// @param other The expression to copy.
        LinExpr(const LinExpr& other)
            : terms_(other.terms_)
            , constant_(other.constant_)
        {
        }

        /// The terms and the constant of `other`, which is left empty: no terms, and the constant zero.
        ///
        /// @param other The expression to move from.
        LinExpr(LinExpr&& other) noexcept
            : terms_(std::move(other.terms_))
            , staging_(std::move(other.staging_))
            , constant_(std::exchange(other.constant_, 0.0))
        {
            other.terms_.clear();
            other.staging_.clear();
        }

        /// Makes this a copy of `other`'s terms and constant.
        ///
        /// @param other The expression to copy.
        /// @return This expression.
        LinExpr& operator=(const LinExpr& other)
        {
            terms_ = other.terms_;
            constant_ = other.constant_;
            return *this;
        }

        /// Takes the terms and the constant of `other`, which is left empty.
        ///
        /// @param other The expression to move from.
        /// @return This expression.
        LinExpr& operator=(LinExpr&& other) noexcept
        {
            if (this != &other)
            {
                terms_ = std::move(other.terms_);
                staging_ = std::move(other.staging_);
                constant_ = std::exchange(other.constant_, 0.0);
                other.terms_.clear();
                other.staging_.clear();
            }
            return *this;
        }

        /// Destroys the terms.
        ~LinExpr() = default;

        /// The expression `expression` appends: its terms, in the order it appends them, and its constant.
        ///
        /// It materialises any expression into one that owns its terms. Its cost is that of appending.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @pre Every coefficient `expression` appends is finite.
        /// @pre The constant that results is finite.
        template<typename E>
            requires(LinearExpression<E> && !std::same_as<E, LinExpr>)
        explicit LinExpr(const E& expression)
        {
            // A fresh expression is read by nothing, so even an expression that reads is appended straight on.
            append_through<Path::kStraight>([&expression](RawSink& sink)
            {
                expression.append_to(sink, 1.0);
            });

            DCHECK(has_finite_coefficients_from(0))
                << "called `LinExpr::LinExpr` with an expression that appends " << first_non_finite_from(0);
            DCHECK(is_finite(constant_)) << "called `LinExpr::LinExpr` with an expression that takes the constant to "
                                         << constant_;
        }

        /// Makes this the expression `expression` appends, read as this expression stood before.
        ///
        /// An expression that holds only values is appended after `clear()`, into the same buffer; any other is
        /// appended into the second buffer and the two are swapped, so a repeated staged assignment allocates in its
        /// first two rounds, until both buffers have grown, and then no more. One form is recognised and appended in
        /// place: an expression led by a view of this expression itself, down the left side of any nesting of
        /// additions and shifts (`e = e + x`, `e = e + x + y`, `e = e + c * x + 1`), appends what follows that view as
        /// `+=` would, so that `total = total + x[i]` in a loop is linear.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return This expression.
        /// @pre Every coefficient `expression` appends is finite.
        /// @pre The constant that results is finite.
        template<typename E>
            requires(LinearExpression<E> && !std::same_as<E, LinExpr>)
        LinExpr& operator=(const E& expression)
        {
            const std::size_t first = assign(expression);

            DCHECK(has_finite_coefficients_from(first))
                << "called `LinExpr::operator=` with an expression that appends " << first_non_finite_from(first);
            DCHECK(is_finite(constant_)) << "called `LinExpr::operator=` with an expression that takes the constant to "
                                         << constant_;
            return *this;
        }

        /// Appends `expression`, read as this expression stood before.
        ///
        /// Appending is `O(1)` amortised per term. An expression that holds only values is appended straight onto
        /// the terms; any other is appended into the second buffer first and then moved onto the end. Neither
        /// allocates within the capacity once the buffers have grown.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression to add.
        /// @return This expression.
        /// @pre Every coefficient `expression` appends is finite.
        /// @pre The constant that results is finite.
        template<typename E>
            requires(LinearExpression<E>)
        LinExpr& operator+=(const E& expression)
        {
            const std::size_t first = terms_.size();
            append_scaled(expression, 1.0);

            DCHECK(has_finite_coefficients_from(first))
                << "called `LinExpr::operator+=` with an expression that appends " << first_non_finite_from(first);
            DCHECK(is_finite(constant_))
                << "called `LinExpr::operator+=` with an expression that takes the constant to " << constant_;
            return *this;
        }

        /// Appends the negation of `expression`, read as this expression stood before, as `+=` does.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression to subtract.
        /// @return This expression.
        /// @pre Every coefficient the negation of `expression` appends is finite.
        /// @pre The constant that results is finite.
        template<typename E>
            requires(LinearExpression<E>)
        LinExpr& operator-=(const E& expression)
        {
            const std::size_t first = terms_.size();
            append_scaled(expression, -1.0);

            DCHECK(has_finite_coefficients_from(first))
                << "called `LinExpr::operator-=` with an expression that appends " << first_non_finite_from(first);
            DCHECK(is_finite(constant_))
                << "called `LinExpr::operator-=` with an expression that takes the constant to " << constant_;
            return *this;
        }

        /// Adds `value` to the constant.
        ///
        /// @tparam S The type of the number.
        /// @param value The number to add.
        /// @return This expression.
        /// @pre `value` is finite.
        /// @pre `constant() + value` is finite.
        template<typename S>
            requires(Scalar<S>)
        LinExpr& operator+=(const S value)
        {
            const double addend = to_double(value);
            DCHECK(is_finite(addend)) << "called `LinExpr::operator+=` with " << addend;
            DCHECK(is_finite(constant_ + addend))
                << "called `LinExpr::operator+=` with " << addend << ", which takes the constant " << constant_
                << " to " << constant_ + addend;

            constant_ += addend;
            return *this;
        }

        /// Subtracts `value` from the constant.
        ///
        /// @tparam S The type of the number.
        /// @param value The number to subtract.
        /// @return This expression.
        /// @pre `value` is finite.
        /// @pre `constant() - value` is finite.
        template<typename S>
            requires(Scalar<S>)
        LinExpr& operator-=(const S value)
        {
            const double subtrahend = to_double(value);
            DCHECK(is_finite(subtrahend)) << "called `LinExpr::operator-=` with " << subtrahend;
            DCHECK(is_finite(constant_ - subtrahend))
                << "called `LinExpr::operator-=` with " << subtrahend << ", which takes the constant " << constant_
                << " to " << constant_ - subtrahend;

            constant_ -= subtrahend;
            return *this;
        }

        /// Multiplies every coefficient and the constant by `factor`, in one pass over the terms.
        ///
        /// A factor of zero leaves terms of the coefficient zero, which `canonicalize` drops.
        ///
        /// @tparam S The type of the number.
        /// @param factor The factor.
        /// @return This expression.
        /// @pre `factor` is finite.
        /// @pre Every coefficient times `factor` is finite.
        /// @pre The constant times `factor` is finite.
        template<typename S>
            requires(Scalar<S>)
        LinExpr& operator*=(const S factor)
        {
            const double multiplier = to_double(factor);
            DCHECK(is_finite(multiplier)) << "called `LinExpr::operator*=` with factor " << multiplier;

            for (Term& term : terms_)
            {
                const double product = term.coefficient() * multiplier;
                DCHECK(is_finite(product))
                    << "called `LinExpr::operator*=` with factor " << multiplier << ", which takes the coefficient "
                    << term.coefficient() << " of " << term.variable() << " to " << product;
                term = Term(term.variable(), product);
            }

            DCHECK(is_finite(constant_ * multiplier))
                << "called `LinExpr::operator*=` with factor " << multiplier << ", which takes the constant "
                << constant_ << " to " << constant_ * multiplier;
            constant_ *= multiplier;
            return *this;
        }

        /// Divides every coefficient and the constant by `divisor`, in one pass over the terms.
        ///
        /// @tparam S The type of the number.
        /// @param divisor The divisor.
        /// @return This expression.
        /// @pre `divisor` is finite.
        /// @pre `divisor` is not zero.
        /// @pre Every coefficient divided by `divisor` is finite.
        /// @pre The constant divided by `divisor` is finite.
        template<typename S>
            requires(Scalar<S>)
        LinExpr& operator/=(const S divisor)
        {
            const double denominator = to_double(divisor);
            DCHECK(is_finite(denominator)) << "called `LinExpr::operator/=` with divisor " << denominator;
            DCHECK(denominator != 0.0) << "called `LinExpr::operator/=` with divisor " << denominator;

            for (Term& term : terms_)
            {
                const double quotient = term.coefficient() / denominator;
                DCHECK(is_finite(quotient))
                    << "called `LinExpr::operator/=` with divisor " << denominator << ", which takes the coefficient "
                    << term.coefficient() << " of " << term.variable() << " to " << quotient;
                term = Term(term.variable(), quotient);
            }

            DCHECK(is_finite(constant_ / denominator))
                << "called `LinExpr::operator/=` with divisor " << denominator << ", which takes the constant "
                << constant_ << " to " << constant_ / denominator;
            constant_ /= denominator;
            return *this;
        }

        /// Appends the term `coefficient · variable`, as a sink. `O(1)` amortised; nothing is merged.
        ///
        /// @param variable The id of the variable.
        /// @param coefficient The coefficient.
        /// @pre `coefficient` is finite.
        void add_term(const VariableId variable, const double coefficient)
        {
            DCHECK(is_finite(coefficient))
                << "called `LinExpr::add_term` with coefficient " << coefficient << " for " << variable;

            terms_.emplace_back(variable, coefficient);
        }

        /// Adds `value` to the constant, as a sink.
        ///
        /// @param value The part of the constant.
        /// @pre `value` is finite.
        /// @pre `constant() + value` is finite.
        void add_constant(const double value)
        {
            DCHECK(is_finite(value)) << "called `LinExpr::add_constant` with " << value;
            DCHECK(is_finite(constant_ + value))
                << "called `LinExpr::add_constant` with " << value << ", which takes the constant " << constant_
                << " to " << constant_ + value;

            constant_ += value;
        }

        /// Removes every term and sets the constant to zero, and keeps the capacity.
        void clear()
        {
            terms_.clear();
            constant_ = 0.0;
        }

        /// Makes room for `term_count` terms in all, so that appending up to that many allocates nothing.
        ///
        /// @param term_count The number of terms to hold without growing.
        void reserve(const std::size_t term_count)
        {
            terms_.reserve(term_count);
        }

        /// Merges the terms of each variable into one, drops those whose coefficients sum to exactly zero, and sorts
        /// the rest by variable. `O(k log k)` for `k` terms: a stable sort and one pass. The stable sort allocates a
        /// buffer of its own where it can.
        ///
        /// The coefficients of a variable are added in the order they stood.
        ///
        /// @pre For each variable, the sum of its coefficients, added in that order, is finite.
        void canonicalize()
        {
            std::ranges::stable_sort(terms_, std::ranges::less{}, &Term::variable);

            auto kept = terms_.begin();
            auto first = terms_.begin();
            while (first != terms_.end())
            {
                const VariableId variable = first->variable();
                double sum = 0.0;
                auto last = first;
                for (; last != terms_.end() && last->variable() == variable; ++last)
                {
                    sum += last->coefficient();
                }

                DCHECK(is_finite(sum)) << "called `LinExpr::canonicalize` where the coefficients of " << variable
                                       << " sum to " << sum;
                if (sum != 0.0)
                {
                    *kept = Term(variable, sum);
                    ++kept;
                }
                first = last;
            }

            terms_.erase(kept, terms_.end());
        }

        /// Whether the expression is canonical: its variables strictly ascending, and no coefficient zero. `O(k)`.
        ///
        /// @return `true` where no variable stands in two terms, the terms are sorted by variable and none has the
        ///     coefficient zero; `true` for an expression without terms.
        [[nodiscard]] bool is_canonical() const
        {
            return std::ranges::adjacent_find(terms_, std::ranges::greater_equal{}, &Term::variable) == terms_.end() &&
                std::ranges::none_of(terms_, [](const double coefficient)
            {
                return coefficient == 0.0;
            }, &Term::coefficient);
        }

        /// The terms, in order.
        ///
        /// @return A view of the terms, valid until the expression is next changed.
        [[nodiscard]] std::span<const Term> terms() const HYLIX_LIFETIME_BOUND
        {
            return terms_;
        }

        /// The constant.
        ///
        /// @return The constant, which is finite.
        [[nodiscard]] double constant() const
        {
            return constant_;
        }

        /// The number of terms.
        ///
        /// @return The number of terms, a variable counted once for each term it stands in.
        [[nodiscard]] std::size_t size() const
        {
            return terms_.size();
        }

        /// Whether there is no term.
        ///
        /// @return `true` where the expression has no term, whatever its constant.
        [[nodiscard]] bool empty() const
        {
            return terms_.empty();
        }

        /// The first term, as the start of the range.
        ///
        /// @return A pointer to the first term, valid until the expression is next changed.
        [[nodiscard]] const Term* begin() const HYLIX_LIFETIME_BOUND
        {
            return terms_.data();
        }

        /// The end of the range of terms.
        ///
        /// @return A pointer past the last term, valid until the expression is next changed.
        [[nodiscard]] const Term* end() const HYLIX_LIFETIME_BOUND
        {
            return terms_.data() + terms_.size();
        }

        /// Appends `scale` times the expression to `sink`: its terms, each scaled, and then its constant, scaled.
        ///
        /// It reads the terms there are when it is called, by their index, and the constant there is then, so `sink`
        /// may be this expression itself: what it appends is not read again.
        ///
        /// @tparam Sink The sink the expression is appended to.
        /// @param sink The sink the expression is appended to.
        /// @param scale The factor the expression is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, const double scale) const
        {
            // Read by index, and only up to the count at entry: where `sink` is this expression, appending grows
            // `terms_` and may move it, which would invalidate an iterator, and the terms appended must not be read.
            const std::size_t term_count = terms_.size();
            const double constant = constant_;
            for (std::size_t index = 0; index < term_count; ++index)
            {
                DCHECK(index < terms_.size()) << "a term read by index " << index << " should lie within the "
                                              << terms_.size() << " terms of the expression";
                const Term term = terms_[index];
                sink.add_term(term.variable(), scale * term.coefficient());
            }
            sink.add_constant(scale * constant);
        }

        /// Prints the expression as `2 variable 0 - variable 1 + 5`, or `0` where it is empty and zero.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param expression The expression to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const LinExpr& expression)
        {
            write_expression(sink, expression, NoNames{});
        }

        /// Writes the text `AbslStringify` writes, `2 variable 0 - variable 1 + 5`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param expression The expression to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const LinExpr& expression)
        {
            return stream << absl::StrCat(expression);
        }

    private:
        /// A sink that appends onto a vector of terms and a constant without checking a value: what `LinExpr`
        /// appends a whole expression through, before it checks what was appended at once.
        ///
        /// It writes through its pointers, so it is movable and not copyable.
        ///
        /// @invariant It points to a vector and a constant of the `LinExpr` that made it, never null, which outlive
        ///     it and are written through nothing else while it is in use.
        class RawSink
        {
        public:
            /// The sink that appends onto `terms` and adds to `constant`.
            ///
            /// @param terms The terms to append onto.
            /// @param constant The constant to add to.
            RawSink(std::vector<Term>& terms HYLIX_LIFETIME_BOUND, double& constant HYLIX_LIFETIME_BOUND)
                : terms_(std::addressof(terms))
                , constant_(std::addressof(constant))
            {
            }

            /// Not copyable: it writes through its pointers.
            RawSink(const RawSink&) = delete;
            /// Not copyable: it writes through its pointers.
            ///
            /// @return This sink.
            RawSink& operator=(const RawSink&) = delete;
            /// Moves the pointers.
            RawSink(RawSink&&) noexcept = default;
            /// Moves the pointers.
            ///
            /// @return This sink.
            RawSink& operator=(RawSink&&) noexcept = default;
            /// Leaves the vector and the constant as they are.
            ~RawSink() = default;

            /// Appends a term, unchecked.
            ///
            /// @param variable The id of the variable.
            /// @param coefficient The coefficient, which the `LinExpr` checks afterwards.
            void add_term(const VariableId variable, const double coefficient)
            {
                terms_->push_back(Term(variable, coefficient, Term::Unchecked{}));
            }

            /// Adds a part of the constant, unchecked.
            ///
            /// @param value The part of the constant.
            void add_constant(const double value)
            {
                *constant_ += value;
            }

        private:
            /// The terms appended onto; never null.
            std::vector<Term>* terms_;
            /// The constant added to; never null.
            double* constant_;
        };

        /// How an expression is appended: straight onto the terms, or staged in the second buffer first.
        enum class Path
        {
            /// Straight onto the terms: for an expression that reads nothing.
            kStraight,
            /// Into the second buffer, and then moved onto the end: for one that may read this expression.
            kStaged,
        };

        /// Whether every coefficient from position `first` on is finite.
        ///
        /// @param first The position of the first term appended.
        /// @return `true` where they all are.
        [[nodiscard]] bool has_finite_coefficients_from(const std::size_t first) const
        {
            DCHECK(first <= terms_.size())
                << "the first term appended, " << first << ", should lie within the " << terms_.size() << " terms";

            return std::ranges::all_of(terms().subspan(first), [](const double coefficient)
            {
                return is_finite(coefficient);
            }, &Term::coefficient);
        }

        /// The first coefficient from position `first` on that is not finite, as the text of a failed check.
        ///
        /// @param first The position of the first term appended.
        /// @return `the coefficient inf for variable 3`; `no coefficient that is not finite` where there is none.
        // Cold: it builds the message of a failed check.
        [[nodiscard]] HYLIX_COLD std::string first_non_finite_from(const std::size_t first) const
        {
            for (const Term term : terms().subspan(std::min(first, terms_.size())))
            {
                if (!is_finite(term.coefficient()))
                {
                    return absl::StrCat("the coefficient ", term.coefficient(), " for ", term.variable());
                }
            }
            return "no coefficient that is not finite";
        }

        /// Appends what `append` appends to the sink it is handed: straight onto the terms, or staged first and then
        /// moved onto the end, as `kPath` says. The one place either path is written.
        ///
        /// @tparam kPath The path.
        /// @tparam Append The type of what appends.
        /// @param append What appends: it is called once, with the sink to append to.
        template<Path kPath, typename Append>
            requires(std::invocable<Append&, RawSink&>)
        void append_through(const Append append)
        {
            if constexpr (kPath == Path::kStraight)
            {
                RawSink sink(terms_, constant_);
                append(sink);
            }
            else
            {
                const double staged_constant = stage(append);
                terms_.insert(terms_.end(), staging_.begin(), staging_.end());
                staging_.clear();
                constant_ += staged_constant;
            }
        }

        /// Appends what `append` appends into the second buffer, emptied first, with the terms and the constant
        /// untouched.
        ///
        /// @tparam Append The type of what appends.
        /// @param append What appends: it is called once, with the sink of the second buffer.
        /// @return The constant that was staged.
        template<typename Append>
            requires(std::invocable<Append&, RawSink&>)
        [[nodiscard]] double stage(Append& append)
        {
            staging_.clear();
            double staged_constant = 0.0;
            RawSink sink(staging_, staged_constant);
            append(sink);
            return staged_constant;
        }

        /// Appends `scale` times `expression`, read as this expression stood before, without checking it.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @param scale The factor it is scaled by.
        template<typename E>
            requires(LinearExpression<E>)
        void append_scaled(const E& expression, const double scale)
        {
            constexpr Path kPath = holds_only_values<E>() ? Path::kStraight : Path::kStaged;
            append_through<kPath>([&expression, scale](RawSink& sink)
            {
                expression.append_to(sink, scale);
            });
        }

        /// Makes this the expression `expression` appends, read as this expression stood before, without checking
        /// it.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return The position of the first term that was appended rather than kept.
        template<typename E>
            requires(LinearExpression<E>)
        std::size_t assign(const E& expression)
        {
            const auto append = [&expression](RawSink& sink)
            {
                expression.append_to(sink, 1.0);
            };
            if constexpr (holds_only_values<E>())
            {
                clear();
                append_through<Path::kStraight>(append);
                return 0;
            }
            else
            {
                constexpr std::optional<Path> kRestPath = rest_path_of<E>();
                if constexpr (kRestPath.has_value())
                {
                    constexpr Path kPath = *kRestPath;
                    const std::size_t first = terms_.size();
                    bool led_by_this = false;
                    append_through<kPath>([this, &expression, &led_by_this](RawSink& sink)
                    {
                        led_by_this = append_after_lead(expression, *this, sink);
                    });
                    if (led_by_this)
                    {
                        return first;
                    }
                }

                const double staged_constant = stage(append);
                terms_.swap(staging_);
                staging_.clear();
                constant_ = staged_constant;
                return 0;
            }
        }

        /// Whether an expression of type `E` is led by a view, down the left side of its additions and shifts, and
        /// if so the path what follows that view is appended on.
        ///
        /// @tparam E The type of the expression.
        /// @return The path of what follows the leading view: straight where it holds only values, staged otherwise;
        ///     none where the expression is not led by a view.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] static consteval std::optional<Path> rest_path_of()
        {
            if constexpr (std::same_as<E, LinExprView>)
            {
                return Path::kStraight;
            }
            else if constexpr (AdditionNode<E>)
            {
                constexpr std::optional<Path> kLeft = rest_path_of<typename E::Left>();
                return kLeft.has_value() && !holds_only_values<typename E::Right>() ? Path::kStaged : kLeft;
            }
            else if constexpr (ShiftedNode<E>)
            {
                return rest_path_of<typename E::Operand>();
            }
            else
            {
                return std::nullopt;
            }
        }

        /// Appends to `sink` what follows the view that leads `expression`, where that view views `target`: each
        /// right operand and each shift, from the innermost out. Where the view views another `LinExpr`, nothing is
        /// appended.
        ///
        /// @tparam E The type of an expression led by a view.
        /// @param expression The expression.
        /// @param target The `LinExpr` the leading view must view.
        /// @param sink The sink.
        /// @return Whether the leading view views `target`, and so whether the rest was appended.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] static bool append_after_lead(const E& expression, const LinExpr& target, RawSink& sink)
        {
            if constexpr (std::same_as<E, LinExprView>)
            {
                return expression.is_view_of(target);
            }
            else if constexpr (AdditionNode<E>)
            {
                const bool led_by_target = append_after_lead(expression.left(), target, sink);
                if (led_by_target)
                {
                    expression.right().append_to(sink, 1.0);
                }
                return led_by_target;
            }
            else
            {
                const bool led_by_target = append_after_lead(expression.operand(), target, sink);
                if (led_by_target)
                {
                    sink.add_constant(expression.constant());
                }
                return led_by_target;
            }
        }

        /// The terms, in the order they were appended; each coefficient finite.
        std::vector<Term> terms_;
        /// The second buffer, which an expression that may read this one is appended into first; empty between
        /// calls, and keeps its capacity.
        std::vector<Term> staging_;
        /// The constant, which is finite.
        double constant_ = 0.0;
    };

    template<typename Sink>
        requires(TermSink<Sink>)
    void LinExprView::append_to(Sink& sink, const double scale) const
    {
        expression_->append_to(sink, scale);
    }

    static_assert(LinearExpression<LinExpr> && TermSink<LinExpr> && LinearExpression<LinExprView>);
    static_assert(std::ranges::contiguous_range<LinExpr> && std::ranges::sized_range<LinExpr>);
    static_assert(std::is_trivially_copyable_v<LinExprView>);
} // namespace hylix

/// `std::format` prints an expression as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::LinExpr>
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

    /// Writes `2 variable 0 - variable 1 + 5` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param expression The expression to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::LinExpr& expression,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(expression), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<LinExpr, char>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_LIN_EXPR_H_F615C4CF_D087_45AA_8054_B85461D871E8
