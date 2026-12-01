// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <memory>

#include "gtest/gtest.h"

#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/operands.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    // An expression that cannot be copied, only moved. Its member is declared and not defined: only the concepts ask
    // for it. It stands outside the anonymous namespace, where a member that is declared and never used is no
    // warning.
    class MoveOnlyExpression
    {
    public:
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, double scale) const;

    private:
        std::unique_ptr<int> owned_;
    };

    namespace
    {

        static_assert(LinearExpression<MoveOnlyExpression>);

        // Each kind of operand is told apart by its type and its value category.
        static_assert(LinExprLvalue<LinExpr&> && LinExprLvalue<const LinExpr&>);
        static_assert(!LinExprLvalue<LinExpr> && !LinExprLvalue<LinExprView&>);
        static_assert(LinExprRvalue<LinExpr> && !LinExprRvalue<LinExpr&> && !LinExprRvalue<const LinExpr>);
        static_assert(VariableOperand<Variable&> && VariableOperand<const BinaryVariable&> &&
                      !VariableOperand<Literal>);
        static_assert(TermOperand<const Term&> && !TermOperand<Variable>);

        // An operand a node holds by value: every expression but a `LinExpr` lvalue, copyable where it is copied.
        static_assert(HeldOperand<Variable&> && HeldOperand<LinExpr> && HeldOperand<LinExprView&>);
        static_assert(!HeldOperand<LinExpr&> && !HeldOperand<const LinExpr&>);
        static_assert(HeldOperand<MoveOnlyExpression> && !HeldOperand<MoveOnlyExpression&>);
        // A const rvalue cannot be moved from, so it is copied, and a move-only one is refused at the call.
        static_assert(!HeldOperand<const MoveOnlyExpression> && HeldOperand<const Variable>);
        static_assert(HeldOperand<const LinExpr>);
        static_assert(!HeldOperand<double> && !HeldOperand<VariableId>);

        // The folding kinds and the others are disjoint.
        static_assert(FoldedFactor<Scaled<Variable>&> && !UnfoldedFactor<Scaled<Variable>&>);
        static_assert(!UnfoldedFactor<Variable> && !UnfoldedFactor<const Term&> && UnfoldedFactor<Literal>);
        static_assert(FoldedShift<Shifted<Term>> && !UnfoldedShift<Shifted<Term>> && UnfoldedShift<Term>);
        static_assert(!UnfoldedFactor<LinExpr&> && !UnfoldedShift<const LinExpr&>);

    } // namespace
} // namespace hylix
