// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <map>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/evaluation.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/term.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/weighted_sum.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/counting_new.h"
#include "hylix/testing/test_point.h"

namespace hylix
{
    // The types below each model `Point` or break it. Their members are declared and not defined: only the concept
    // asks for them. They stand outside the anonymous namespace, where a member that is declared and never used is
    // no warning.

    // Gives a value by variable.
    class ValuesByVariable
    {
    public:
        double operator[](Variable variable) const;
    };

    // Lends a value by variable.
    class LentValuesByVariable
    {
    public:
        const double& operator[](Variable variable) const;
    };

    // Gives a value by id, not by variable.
    class ValuesById
    {
    public:
        double operator[](VariableId variable) const;
    };

    // Gives a whole number by variable.
    class CountsByVariable
    {
    public:
        long operator[](Variable variable) const; // NOLINT(google-runtime-int): the clause this case breaks.
    };

    // Gives a value by variable only while it may be changed.
    class ChangingValues
    {
    public:
        double operator[](Variable variable);
    };

    namespace
    {

        using ::hylix::testing::Allocations;
        using ::hylix::testing::allocations_on_this_thread;
        using ::hylix::testing::TestPoint;

        static_assert(Point<ValuesByVariable>);
        static_assert(Point<LentValuesByVariable>);
        static_assert(Point<TestPoint>);
        static_assert(!Point<ValuesById>);
        static_assert(!Point<CountsByVariable>);
        static_assert(!Point<ChangingValues>);
        // A table indexed by a bare number speaks no variable.
        static_assert(!Point<std::vector<double>>);
        static_assert(!Point<std::map<VariableId, double>>);

        constexpr Variable kX(VariableId{0});
        constexpr Variable kY(VariableId{1});
        constexpr Variable kZ(VariableId{2});

        TEST(EvaluationTest, TheValueOfAVariableIsItsValueInThePoint)
        {
            const TestPoint point({1.5, -2.0, 4.0});

            EXPECT_EQ(evaluate(kY, point), -2.0);
            EXPECT_EQ(evaluate(Term(kZ.id(), 0.5), point), 2.0);
        }

        TEST(EvaluationTest, TheValueOfAnExpressionIsItsConstantPlusEachCoefficientTimesItsValue)
        {
            const TestPoint point({1.5, -2.0, 4.0});

            EXPECT_EQ(evaluate(2 * kX - kY + 0.25 * kZ + 3, point), 3.0 + 2.0 + 1.0 + 3.0);
            EXPECT_EQ(evaluate(7 - (kX + kX), point), 4.0);
        }

        TEST(EvaluationTest, TheValueOfANegatedLiteralIsOneLessItsVariable)
        {
            const TestPoint point({0.0, 1.0});

            EXPECT_EQ(evaluate(!BinaryVariable(kX.id()), point), 1.0);
            EXPECT_EQ(evaluate(!BinaryVariable(kY.id()), point), 0.0);
        }

        TEST(EvaluationTest, TheValueOfAnEmptyExpressionIsItsConstant)
        {
            const TestPoint point({});
            LinExpr constant;
            constant.add_constant(-6.5);

            EXPECT_EQ(evaluate(LinExpr{}, point), 0.0);
            EXPECT_EQ(evaluate(constant, point), -6.5);
        }

        TEST(EvaluationTest, TheValuesOfSumsAndDotProductsAddUp)
        {
            const TestPoint point({1.0, 2.0, 3.0});
            const std::vector<Variable> variables = {kX, kY, kZ};
            const std::vector<double> cost = {3.0, 2.0, 1.0};

            EXPECT_EQ(evaluate(sum(variables), point), 6.0);
            EXPECT_EQ(evaluate(dot(cost, variables), point), 10.0);
        }

        TEST(EvaluationTest, TermsAreAddedInTheOrderTheExpressionAppendsThem)
        {
            // `1e16 + 1` rounds back to `1e16` in a `double`, so the order of the additions shows in the value.
            const TestPoint point({1e16, 1.0, -1e16});

            EXPECT_EQ(evaluate(kX + kY + kZ, point), 0.0);
            EXPECT_EQ(evaluate(kX + kZ + kY, point), 1.0);
        }

        TEST(EvaluationTest, EvaluatingAllocatesNothing)
        {
            const TestPoint point({1.0, 2.0, 3.0});
            const std::vector<Variable> variables = {kX, kY, kZ};

            const Allocations before = allocations_on_this_thread();
            const double value = evaluate(2 * sum(variables) - kZ + 1, point);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(value, 10.0);
        }


    } // namespace
} // namespace hylix
