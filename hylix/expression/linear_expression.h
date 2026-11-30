// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a linear expression is, `LinearExpression`, and how a node of an expression holds an operand, `HeldAs`.
///
/// A linear expression is `Σ coefficient · variable + constant`, and is defined by the one thing everything that
/// receives one asks of it: it appends itself, scaled by a factor, to a sink of terms. Variables, terms, literals,
/// the lazy nodes `x + 2 * y` builds, `LinExpr`, `sum` and `dot` all model it.
///
/// A node holds each operand as a value, never as a reference: `HeldAs<T>` is the type it keeps for an operand
/// given as `T`. An operand is copied, or moved where it is an rvalue, but a `LinExpr` lvalue, which is viewed
/// rather than copied; the two classes of `lin_expr.h` are declared here for that.
///
/// The file uses `term_sink.h` of the library. Every expression of the library, and every function that takes
/// one, uses it.

#ifndef HYLIX_EXPRESSION_LINEAR_EXPRESSION_H_9053B9FA_1813_4A1A_AE06_142253833534
#define HYLIX_EXPRESSION_LINEAR_EXPRESSION_H_9053B9FA_1813_4A1A_AE06_142253833534

#include <concepts>
#include <type_traits>

#include "hylix/expression/term_sink.h"

namespace hylix
{
    /// A linear expression: `expression.append_to(sink, scale)` appends `scale` times the expression to any sink of
    /// terms, and answers nothing; the expression is an object type and can be moved.
    ///
    /// A reference to an expression is not one, so that no node can be made to hold a reference.
    /// `append_to` is a member template, bounded by `TermSink`, and is called on a `const` expression: appending
    /// changes the sink and never the expression. The scale is passed down a tree of nodes, so that `-(a + b)` and
    /// `3 * sum(x)` cost no pass of their own. A number alone is no expression, so no operator of the library is a
    /// candidate where neither side is one.
    ///
    /// @tparam E The type of the expression.
    template<typename E>
    concept LinearExpression = std::is_object_v<E> && std::move_constructible<E> &&
        requires(const E& expression, TermSinkArchetype& sink, double scale) {
            { expression.append_to(sink, scale) } -> std::same_as<void>;
        };

    class LinExpr;
    class LinExprView;

    /// The type a node keeps for an operand given as `T`: a view of a `LinExpr` lvalue, and a copy of anything else,
    /// made from the operand or moved from it.
    ///
    /// A leaf and a node are a few words, so a copy costs nothing, and a node that holds copies is sound wherever it
    /// goes; a `LinExpr` rvalue is moved in, since the temporary would die. A copy of a `LinExpr` lvalue would cost a
    /// pass over its terms, so it alone is viewed, and the view must not outlive it.
    ///
    /// @tparam T The type the operand is given as: a reference for an lvalue, the plain type for an rvalue.
    template<typename T>
        requires(LinearExpression<std::remove_cvref_t<T>>)
    using HeldAs = std::conditional_t<std::is_lvalue_reference_v<T> && std::same_as<std::remove_cvref_t<T>, LinExpr>,
                                      LinExprView, std::remove_cvref_t<T>>;
} // namespace hylix

#endif // HYLIX_EXPRESSION_LINEAR_EXPRESSION_H_9053B9FA_1813_4A1A_AE06_142253833534
