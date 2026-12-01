// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <limits>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"

#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/term.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    namespace
    {

        using ::hylix::testing::AppendedTerm;
        using ::hylix::testing::AppendedTerms;
        using ::hylix::testing::terms_of;

        // Whether each node can be made of an operand of type `T`. It is asked through a concept, since outside a
        // template a requirement that cannot be met is an error and not an answer.
        template<typename T>
        concept NodeOperand = requires {
            typename Scaled<T>;
            typename Shifted<T>;
            typename Addition<T, Variable>;
            typename Addition<Variable, T>;
        };

        // A node holds values: none can be made of a reference.
        static_assert(NodeOperand<Variable> && NodeOperand<LinExpr>);
        static_assert(!NodeOperand<Variable&> && !NodeOperand<const LinExpr&> && !NodeOperand<Term&&>);

        static_assert(LinearExpression<Scaled<Variable>>);
        static_assert(LinearExpression<Shifted<Term>>);
        static_assert(LinearExpression<Addition<Variable, Literal>>);
        static_assert(LinearExpression<Addition<Scaled<Variable>, Shifted<Addition<Term, Variable>>>>);

        // A node of leaves is a few words, held and passed by value.
        static_assert(std::is_trivially_copyable_v<Scaled<Variable>> &&
                      sizeof(Scaled<Variable>) == 2 * sizeof(std::size_t));
        static_assert(std::is_trivially_copyable_v<Shifted<Term>> && sizeof(Shifted<Term>) == 24);
        static_assert(std::is_trivially_copyable_v<Addition<Variable, Variable>> &&
                      sizeof(Addition<Variable, Variable>) == 2 * sizeof(std::size_t));

        // Each node names its operands' types.
        static_assert(std::same_as<Scaled<Term>::Operand, Term>);
        static_assert(std::same_as<Shifted<Variable>::Operand, Variable>);
        static_assert(std::same_as<Addition<Variable, Term>::Left, Variable>);
        static_assert(std::same_as<Addition<Variable, Term>::Right, Term>);

        // The concepts of the nodes tell each node from the others and from a leaf, whatever its value category.
        static_assert(ScaledNode<Scaled<Variable>> && ScaledNode<const Scaled<Variable>&>);
        static_assert(!ScaledNode<Shifted<Variable>> && !ScaledNode<Variable> && !ScaledNode<int>);
        static_assert(ShiftedNode<Shifted<Term>> && ShiftedNode<Shifted<Term>&&>);
        static_assert(!ShiftedNode<Scaled<Term>> && !ShiftedNode<Term>);
        static_assert(AdditionNode<Addition<Variable, Variable>> && AdditionNode<Addition<Variable, Variable>&>);
        static_assert(!AdditionNode<Scaled<Variable>> && !AdditionNode<Variable>);

        constexpr Variable kX(VariableId{0});
        constexpr Variable kY(VariableId{1});

        TEST(NodesTest, AScaledNodeAppendsItsOperandScaledByItsFactor)
        {
            const Scaled<Variable> scaled(kX, 3.0);
            AppendedTerms appended;

            scaled.append_to(appended, 2.0);

            EXPECT_EQ(appended,
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{0}, .coefficient = 6.0}},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(scaled.factor(), 3.0);
            EXPECT_EQ(scaled.operand().id(), VariableId{0});
        }

        TEST(NodesTest, AScaleIsPassedDownThroughNestedNodes)
        {
            const Scaled<Scaled<Term>> twice(Scaled<Term>(Term(VariableId{1}, 0.5), -4.0), 3.0);

            EXPECT_EQ(terms_of(twice),
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{1}, .coefficient = -6.0}},
                          .constant = 0.0,
                      }));
        }

        TEST(NodesTest, AShiftedNodeAppendsItsOperandAndThenItsConstantScaled)
        {
            const Shifted<Variable> shifted(kY, 4.0);
            AppendedTerms appended;

            shifted.append_to(appended, -2.0);

            EXPECT_EQ(appended,
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{1}, .coefficient = -2.0}},
                          .constant = -8.0,
                      }));
            EXPECT_EQ(shifted.constant(), 4.0);
            EXPECT_EQ(shifted.operand().id(), VariableId{1});
        }

        TEST(NodesTest, AnAdditionAppendsItsLeftOperandAndThenItsRight)
        {
            const Addition<Variable, Term> addition(kY, Term(VariableId{0}, 2.0));

            EXPECT_EQ(terms_of(addition),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{1}, .coefficient = 1.0},
                                  AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0},
                              },
                          .constant = 0.0,
                      }));
            EXPECT_EQ(addition.left().id(), VariableId{1});
            EXPECT_EQ(addition.right().coefficient(), 2.0);
        }

        TEST(NodesTest, ASubtractionIsTheAdditionOfTheRightOperandScaledByMinusOne)
        {
            const Addition<Shifted<Variable>, Scaled<Literal>> difference(
                Shifted<Variable>(kX, 1.0), Scaled<Literal>(!BinaryVariable(kY.id()), -1.0));

            // `(x + 1) - (1 - y)` is `x + y`, the constants cancelling.
            EXPECT_EQ(terms_of(difference),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{0}, .coefficient = 1.0},
                                  AppendedTerm{.variable = VariableId{1}, .coefficient = 1.0},
                              },
                          .constant = 0.0,
                      }));
        }

        TEST(NodesTest, AnOperandMovesOutOfAnRvalueNode)
        {
            Scaled<Variable> scaled(kX, 2.0);

            const Variable operand = std::move(scaled).operand();

            EXPECT_EQ(operand.id(), VariableId{0});
        }

#if HYLIX_ASSERTIONS_ON
        TEST(NodesDeathTest, AnInfiniteFactorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Scaled<Variable>(kX, -kInfinity)),
                         "called `Scaled::Scaled` with factor -inf");
        }

        TEST(NodesDeathTest, ANanFactorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Scaled<Variable>(kX, std::numeric_limits<double>::quiet_NaN())),
                         "called `Scaled::Scaled` with factor -?nan");
        }

        TEST(NodesDeathTest, AnInfiniteConstantEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Shifted<Variable>(kX, kInfinity)),
                         "called `Shifted::Shifted` with constant inf");
        }

        TEST(NodesDeathTest, ANanConstantEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Shifted<Variable>(kX, std::numeric_limits<double>::quiet_NaN())),
                         "called `Shifted::Shifted` with constant -?nan");
        }
#endif

    } // namespace
} // namespace hylix
