// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the operators ask of an operand: the concepts that sort the operands of `+`, `-`, `*` and `/` into the
/// kinds each overload takes.
///
/// An operand is taken by forwarding reference, so its deduced type says its value category as well as its kind.
/// Each overload of an operator takes one kind, and the kinds are disjoint, so no call is ambiguous and no overload
/// rests on partial ordering: a `LinExpr` lvalue, which is viewed and lent; a `LinExpr` rvalue on the left, whose
/// buffer is reused; a variable or a term, which a number folds into a `Term`; a scaled or a shifted node, which a
/// number folds into; and every other expression, held by a copy or moved in.
///
/// The file uses `linear_expression.h`, `nodes.h` and the leaves of the library. `arithmetic.h` uses it.

#ifndef HYLIX_EXPRESSION_OPERANDS_H_2D5D7657_3DE3_4B38_9C87_F95953CC50F9
#define HYLIX_EXPRESSION_OPERANDS_H_2D5D7657_3DE3_4B38_9C87_F95953CC50F9

#include <concepts>
#include <type_traits>

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/term.h"
#include "hylix/expression/variable.h"

namespace hylix
{
    /// An operand of an operator: an expression of any value category, as a forwarding reference deduces it.
    ///
    /// @tparam T The deduced type: a reference for an lvalue, the plain type for an rvalue.
    template<typename T>
    concept ExpressionOperand = LinearExpression<std::remove_cvref_t<T>>;

    /// An operand that is a `LinExpr` lvalue, which a node views and an operator lends.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept LinExprLvalue = std::is_lvalue_reference_v<T> && std::same_as<std::remove_cvref_t<T>, LinExpr>;

    /// An operand that is a `LinExpr` rvalue, which an operator may reuse.
    ///
    /// @tparam T The deduced type: the plain `LinExpr` exactly where a forwarding reference received an rvalue.
    template<typename T>
    concept LinExprRvalue = std::same_as<T, LinExpr>;

    /// An operand that a node holds by value: any expression but a `LinExpr` lvalue, moved in where it is a non-`const`
    /// rvalue, and copyable otherwise, since an lvalue or a `const` rvalue is then copied.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept HeldOperand = ExpressionOperand<T> && !LinExprLvalue<T> &&
        (std::same_as<T, std::remove_cvref_t<T>> || std::copy_constructible<std::remove_cvref_t<T>>);

    /// An operand that is a variable, binary or not: a number times it is a `Term`.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept VariableOperand =
        std::same_as<std::remove_cvref_t<T>, Variable> || std::same_as<std::remove_cvref_t<T>, BinaryVariable>;

    /// An operand that is a term: a number times it is a `Term`.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept TermOperand = std::same_as<std::remove_cvref_t<T>, Term>;

    /// An operand that is a scaled node a number folds into, giving a scaled node of the same operand.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept FoldedFactor = ScaledNode<T> && HeldOperand<T>;

    /// An operand that is a shifted node a number folds into, giving a shifted node of the same operand.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept FoldedShift = ShiftedNode<T> && HeldOperand<T>;

    /// An operand that a number times it, or it divided by a number, holds in a new `Scaled` node: every operand
    /// held by value but a variable, a term and a scaled node, which fold.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept UnfoldedFactor = HeldOperand<T> && !VariableOperand<T> && !TermOperand<T> && !ScaledNode<T>;

    /// An operand that a number added to it holds in a new `Shifted` node: every operand held by value but a shifted
    /// node, which folds.
    ///
    /// @tparam T The deduced type.
    template<typename T>
    concept UnfoldedShift = HeldOperand<T> && !ShiftedNode<T>;
} // namespace hylix

#endif // HYLIX_EXPRESSION_OPERANDS_H_2D5D7657_3DE3_4B38_9C87_F95953CC50F9
