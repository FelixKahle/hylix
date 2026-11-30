// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The sides of a comparison: what an operand of `<=`, `>=` and `==` is, and the difference of two expressions, which
/// a comparison of two expressions holds against zero.
///
/// An operand is taken by forwarding reference, as the operators of the expressions take one, so its deduced type
/// says its value category as well as its kind: an expression held by a copy or moved in, a `LinExpr` lvalue, which is
/// viewed, or a constraint open on one side, which a number closes. `L <= R` holds `L - R` as the node `Addition<L,
/// Scaled<R>>` whatever the two sides are, a `LinExpr` rvalue on the left among them, so that every comparison of two
/// expressions gives one shape.
///
/// The file uses `linear_constraint.h`, `linear_expression.h`, `nodes.h` and `operands.h` of the library.
/// `comparison.h` uses it.

#ifndef HYLIX_CONSTRAINT_SIDES_H_3BC77B43_F482_41BC_A245_650B2513C07A
#define HYLIX_CONSTRAINT_SIDES_H_3BC77B43_F482_41BC_A245_650B2513C07A

#include <concepts>
#include <type_traits>
#include <utility>

#include "hylix/constraint/linear_constraint.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/operands.h"

namespace hylix
{
    /// An expression as a side of a comparison: one a node holds by a copy or by moving it in, or a `LinExpr` lvalue,
    /// which it views.
    ///
    /// @tparam T The deduced type: a reference for an lvalue, the plain type for an rvalue.
    template<typename T>
    concept ComparedOperand = HeldOperand<T> || LinExprLvalue<T>;

    /// A constraint as the left side of the second comparison of a chain: one in the chain state `kChain`, moved from
    /// where it is a non-`const` rvalue, and copyable otherwise, since an lvalue or a `const` rvalue is then copied.
    ///
    /// @tparam T The deduced type: a reference for an lvalue, the plain type for an rvalue.
    /// @tparam kChain The chain state the constraint must be in.
    template<typename T, Chain kChain>
    concept OpenConstraintOperand =
        Constraint<std::remove_cvref_t<T>> && std::remove_cvref_t<T>::kChainState == kChain &&
        (std::same_as<T, std::remove_cvref_t<T>> || std::copy_constructible<std::remove_cvref_t<T>>);

    /// The expression a comparison of `L` and `R` holds against zero: `L - R`, the left side and the right scaled by
    /// `-1`, each held as `HeldAs` says.
    ///
    /// @tparam L The deduced type of the left side.
    /// @tparam R The deduced type of the right side.
    template<typename L, typename R>
        requires(ComparedOperand<L> && ComparedOperand<R>)
    using Difference = Addition<HeldAs<L>, Scaled<HeldAs<R>>>;

    /// The difference of two sides of a comparison, `left - right`, as the node `Difference<L, R>`.
    ///
    /// @tparam L The deduced type of the left side.
    /// @tparam R The deduced type of the right side.
    /// @param left The left side: copied, moved in, or viewed where it is a `LinExpr` lvalue.
    /// @param right The right side: copied, moved in, or viewed where it is a `LinExpr` lvalue.
    /// @return The node that appends `left` and then `-1` times `right`.
    template<typename L, typename R>
        requires(ComparedOperand<L> && ComparedOperand<R>)
    [[nodiscard]] constexpr Difference<L, R> difference_of(L&& left, R&& right)
    {
        return Difference<L, R>(HeldAs<L>(std::forward<L>(left)),
                                Scaled<HeldAs<R>>(HeldAs<R>(std::forward<R>(right)), -1.0));
    }
} // namespace hylix

#endif // HYLIX_CONSTRAINT_SIDES_H_3BC77B43_F482_41BC_A245_650B2513C07A
