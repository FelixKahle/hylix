// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Logic over binary variables, each a linear constraint that says exactly what its name says: `at_least_one`,
/// `at_most_one`, `exactly_one`, `at_least`, `at_most`, `exactly`, `implies` and `equivalent`.
///
/// Every helper takes `LiteralLike` arguments alone, so a continuous variable is refused by the compiler at the
/// helper, and `!x` exists for a `BinaryVariable` alone. The cardinality helpers take their literals in two forms: as
/// one or more arguments, `at_least_one(a, !b, c)`, held by value with no allocation; or as one forward range of
/// literals, held as `sum` holds a range: a view of an lvalue the caller keeps, which the parameter marks
/// `HYLIX_LIFETIME_BOUND`, the owner of an rvalue, a copy of a view. There is no form of a braced list: a
/// `std::initializer_list` dies with the statement it is written in, so a constraint made from one would either
/// dangle or copy it to the heap, clause by clause. A count is a `std::size_t`. A clause in conjunctive normal form
/// is one call; a formula is a loop of them.
///
/// A negated literal carries a constant, `!b` being `1 - b`, which the model moves into the bound:
/// `at_least_one(a, !b)` is the row `a - b >= 0`. The mark on a range sees one step, as `sum`'s does.
///
/// The file uses `comparison.h`, `linear_constraint.h`, `literal_sum.h`, the expressions, `walk.h` and
/// `attributes.h` of the library. Every caller who writes logic over binaries uses it.

#ifndef HYLIX_CONSTRAINT_LOGIC_H_CB49CEE3_9A79_4883_BE8D_87148E60541B
#define HYLIX_CONSTRAINT_LOGIC_H_CB49CEE3_9A79_4883_BE8D_87148E60541B

#include <cstddef>
#include <utility>

#include "hylix/constraint/comparison.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/constraint/literal_sum.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/walk.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// The constraint that at least one of the literals is 1, of literals written as arguments: `sum(literals) >= 1`, a
    /// clause.
    ///
    /// The literals are held by value, added as the operators add them, so the constraint allocates nothing. A
    /// negated literal carries its constant into the expression, which the model moves into the bound.
    ///
    /// @tparam Ls The types of the literals: binary variables, literals, or what converts to one.
    /// @param literals The literals, one or more.
    /// @return The constraint of their sum and the bounds `Bounds::at_least(1)`.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LinearConstraint<LiteralSum<Ls...>> at_least_one(const Ls&... literals)
    {
        return sum_of_literals(literals...) >= 1;
    }

    /// The constraint that at least one of the literals is 1, of a range the caller keeps: `sum(literals) >= 1`, a
    /// clause, which views the range.
    ///
    /// The range is walked each time the constraint is appended, and must outlive the constraint; no literal is at
    /// least one, so of an empty range it is a row that holds nowhere.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param literals The range of literals, which must outlive the constraint.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_least(1)`.
    template<typename R>
        requires(LiteralRange<R> && BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_least_one(R&& literals HYLIX_LIFETIME_BOUND)
    {
        return sum(literals, AsLiteral{}) >= 1;
    }

    /// The constraint that at least one of the literals is 1, of a range the constraint may hold: `sum(literals) >= 1`,
    /// a clause of an rvalue, which it owns, or of a view, which it copies.
    ///
    /// The range is walked each time the constraint is appended; no literal is at least one, so of an empty range it is
    /// a row that holds nowhere.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param literals The range of literals.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_least(1)`.
    template<typename R>
        requires(LiteralRange<R> && !BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_least_one(R&& literals)
    {
        return sum(std::forward<R>(literals), AsLiteral{}) >= 1;
    }

    /// The constraint that at most one of the literals is 1, of literals written as arguments: `sum(literals) <= 1`, a
    /// packing row.
    ///
    /// The literals are held by value, added as the operators add them, so the constraint allocates nothing. A
    /// negated literal carries its constant into the expression, which the model moves into the bound.
    ///
    /// @tparam Ls The types of the literals: binary variables, literals, or what converts to one.
    /// @param literals The literals, one or more.
    /// @return The constraint of their sum and the bounds `Bounds::at_most(1)`.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LinearConstraint<LiteralSum<Ls...>> at_most_one(const Ls&... literals)
    {
        return sum_of_literals(literals...) <= 1;
    }

    /// The constraint that at most one of the literals is 1, of a range the caller keeps: `sum(literals) <= 1`, a
    /// packing row, which views the range.
    ///
    /// The range is walked each time the constraint is appended, and must outlive the constraint; of an empty range it
    /// is a row that holds always.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param literals The range of literals, which must outlive the constraint.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_most(1)`.
    template<typename R>
        requires(LiteralRange<R> && BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_most_one(R&& literals HYLIX_LIFETIME_BOUND)
    {
        return sum(literals, AsLiteral{}) <= 1;
    }

    /// The constraint that at most one of the literals is 1, of a range the constraint may hold: `sum(literals) <= 1`,
    /// a packing row of an rvalue, which it owns, or of a view, which it copies.
    ///
    /// The range is walked each time the constraint is appended; of an empty range it is a row that holds always.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param literals The range of literals.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_most(1)`.
    template<typename R>
        requires(LiteralRange<R> && !BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_most_one(R&& literals)
    {
        return sum(std::forward<R>(literals), AsLiteral{}) <= 1;
    }

    /// The constraint that exactly one of the literals is 1, of literals written as arguments: `sum(literals) == 1`, an
    /// assignment row.
    ///
    /// The literals are held by value, added as the operators add them, so the constraint allocates nothing. A
    /// negated literal carries its constant into the expression, which the model moves into the bound.
    ///
    /// @tparam Ls The types of the literals: binary variables, literals, or what converts to one.
    /// @param literals The literals, one or more.
    /// @return The constraint of their sum and the bounds `Bounds::equal(1)`.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LinearConstraint<LiteralSum<Ls...>> exactly_one(const Ls&... literals)
    {
        return sum_of_literals(literals...) == 1;
    }

    /// The constraint that exactly one of the literals is 1, of a range the caller keeps: `sum(literals) == 1`, an
    /// assignment row, which views the range.
    ///
    /// The range is walked each time the constraint is appended, and must outlive the constraint; of an empty range it
    /// is a row that holds nowhere.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param literals The range of literals, which must outlive the constraint.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::equal(1)`.
    template<typename R>
        requires(LiteralRange<R> && BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> exactly_one(R&& literals HYLIX_LIFETIME_BOUND)
    {
        return sum(literals, AsLiteral{}) == 1;
    }

    /// The constraint that exactly one of the literals is 1, of a range the constraint may hold: `sum(literals) == 1`,
    /// an assignment row of an rvalue, which it owns, or of a view, which it copies.
    ///
    /// The range is walked each time the constraint is appended; of an empty range it is a row that holds nowhere.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param literals The range of literals.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::equal(1)`.
    template<typename R>
        requires(LiteralRange<R> && !BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> exactly_one(R&& literals)
    {
        return sum(std::forward<R>(literals), AsLiteral{}) == 1;
    }

    /// The constraint that at least `count` of the literals are 1, of literals written as arguments: `sum(literals) >=
    /// count`, a cardinality row.
    ///
    /// The literals are held by value, added as the operators add them, so the constraint allocates nothing. A
    /// negated literal carries its constant into the expression, which the model moves into the bound.
    ///
    /// @tparam Ls The types of the literals: binary variables, literals, or what converts to one.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The literals, one or more.
    /// @return The constraint of their sum and the bounds `Bounds::at_least(count)`.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LinearConstraint<LiteralSum<Ls...>> at_least(const std::size_t count, const Ls&... literals)
    {
        return sum_of_literals(literals...) >= count;
    }

    /// The constraint that at least `count` of the literals are 1, of a range the caller keeps: `sum(literals) >=
    /// count`, a cardinality row, which views the range.
    ///
    /// The range is walked each time the constraint is appended, and must outlive the constraint; `at_least(0, ...)`
    /// holds always and is made as written.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The range of literals, which must outlive the constraint.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_least(count)`.
    template<typename R>
        requires(LiteralRange<R> && BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_least(const std::size_t count,
                                                                          R&& literals HYLIX_LIFETIME_BOUND)
    {
        return sum(literals, AsLiteral{}) >= count;
    }

    /// The constraint that at least `count` of the literals are 1, of a range the constraint may hold: `sum(literals)
    /// >= count`, a cardinality row of an rvalue, which it owns, or of a view, which it copies.
    ///
    /// The range is walked each time the constraint is appended; `at_least(0, ...)` holds always and is made as
    /// written.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The range of literals.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_least(count)`.
    template<typename R>
        requires(LiteralRange<R> && !BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_least(const std::size_t count, R&& literals)
    {
        return sum(std::forward<R>(literals), AsLiteral{}) >= count;
    }

    /// The constraint that at most `count` of the literals are 1, of literals written as arguments: `sum(literals) <=
    /// count`, a cardinality row.
    ///
    /// The literals are held by value, added as the operators add them, so the constraint allocates nothing. A
    /// negated literal carries its constant into the expression, which the model moves into the bound.
    ///
    /// @tparam Ls The types of the literals: binary variables, literals, or what converts to one.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The literals, one or more.
    /// @return The constraint of their sum and the bounds `Bounds::at_most(count)`.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LinearConstraint<LiteralSum<Ls...>> at_most(const std::size_t count, const Ls&... literals)
    {
        return sum_of_literals(literals...) <= count;
    }

    /// The constraint that at most `count` of the literals are 1, of a range the caller keeps: `sum(literals) <=
    /// count`, a cardinality row, which views the range.
    ///
    /// The range is walked each time the constraint is appended, and must outlive the constraint; `at_most(n, ...)`
    /// over `n` literals holds always and is made as written.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The range of literals, which must outlive the constraint.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_most(count)`.
    template<typename R>
        requires(LiteralRange<R> && BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_most(const std::size_t count,
                                                                         R&& literals HYLIX_LIFETIME_BOUND)
    {
        return sum(literals, AsLiteral{}) <= count;
    }

    /// The constraint that at most `count` of the literals are 1, of a range the constraint may hold: `sum(literals) <=
    /// count`, a cardinality row of an rvalue, which it owns, or of a view, which it copies.
    ///
    /// The range is walked each time the constraint is appended; `at_most(n, ...)` over `n` literals holds always and
    /// is made as written.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The range of literals.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::at_most(count)`.
    template<typename R>
        requires(LiteralRange<R> && !BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> at_most(const std::size_t count, R&& literals)
    {
        return sum(std::forward<R>(literals), AsLiteral{}) <= count;
    }

    /// The constraint that exactly `count` of the literals are 1, of literals written as arguments: `sum(literals) ==
    /// count`, a cardinality row.
    ///
    /// The literals are held by value, added as the operators add them, so the constraint allocates nothing. A
    /// negated literal carries its constant into the expression, which the model moves into the bound.
    ///
    /// @tparam Ls The types of the literals: binary variables, literals, or what converts to one.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The literals, one or more.
    /// @return The constraint of their sum and the bounds `Bounds::equal(count)`.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LinearConstraint<LiteralSum<Ls...>> exactly(const std::size_t count, const Ls&... literals)
    {
        return sum_of_literals(literals...) == count;
    }

    /// The constraint that exactly `count` of the literals are 1, of a range the caller keeps: `sum(literals) ==
    /// count`, a cardinality row, which views the range.
    ///
    /// The range is walked each time the constraint is appended, and must outlive the constraint; of an empty range it
    /// holds where `count` is 0.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The range of literals, which must outlive the constraint.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::equal(count)`.
    template<typename R>
        requires(LiteralRange<R> && BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> exactly(const std::size_t count,
                                                                         R&& literals HYLIX_LIFETIME_BOUND)
    {
        return sum(literals, AsLiteral{}) == count;
    }

    /// The constraint that exactly `count` of the literals are 1, of a range the constraint may hold: `sum(literals) ==
    /// count`, a cardinality row of an rvalue, which it owns, or of a view, which it copies.
    ///
    /// The range is walked each time the constraint is appended; of an empty range it holds where `count` is 0.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param count The number of literals that are 1 it compares with.
    /// @param literals The range of literals.
    /// @return The constraint of the sum of the literals and the bounds `Bounds::equal(count)`.
    template<typename R>
        requires(LiteralRange<R> && !BorrowedRange<R>)
    [[nodiscard]] constexpr LinearConstraint<LiteralRangeSum<R>> exactly(const std::size_t count, R&& literals)
    {
        return sum(std::forward<R>(literals), AsLiteral{}) == count;
    }

    /// The constraint that `antecedent` implies `consequent`: `antecedent <= consequent`, which holds unless the
    /// first is 1 and the second 0.
    ///
    /// @param antecedent The literal that, where it is 1, makes the other 1.
    /// @param consequent The literal made 1.
    /// @return The constraint of `antecedent - consequent` and the bounds `Bounds::at_most(0)`.
    [[nodiscard]] constexpr LinearConstraint<Addition<Literal, Scaled<Literal>>> implies(const Literal antecedent,
                                                                                         const Literal consequent)
    {
        return antecedent <= consequent;
    }

    /// The constraint that two literals are equivalent: `first == second`, which holds where both are 1 or both 0.
    ///
    /// @param first The first literal.
    /// @param second The second literal.
    /// @return The constraint of `first - second` and the bounds `Bounds::equal(0)`.
    [[nodiscard]] constexpr LinearConstraint<Addition<Literal, Scaled<Literal>>> equivalent(const Literal first,
                                                                                            const Literal second)
    {
        return first == second;
    }
} // namespace hylix

#endif // HYLIX_CONSTRAINT_LOGIC_H_CB49CEE3_9A79_4883_BE8D_87148E60541B
