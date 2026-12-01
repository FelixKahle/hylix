// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    // An expression that cannot be copied, only moved. Its member is declared and not defined: only the concepts ask
    // for it. It stands outside the anonymous namespace, where a member that is declared and never used is no
    // warning.
    class MoveOnlyExpression
    {
    public:
        MoveOnlyExpression() = default;
        MoveOnlyExpression(const MoveOnlyExpression&) = delete;
        MoveOnlyExpression& operator=(const MoveOnlyExpression&) = delete;
        MoveOnlyExpression(MoveOnlyExpression&&) = default;
        MoveOnlyExpression& operator=(MoveOnlyExpression&&) = default;
        ~MoveOnlyExpression() = default;

        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, double scale) const;
    };

    namespace
    {

        using ::hylix::testing::AppendedTerm;
        using ::hylix::testing::AppendedTerms;
        using ::hylix::testing::terms_of;

        constexpr Variable kX(VariableId{0});
        constexpr Variable kY(VariableId{1});
        constexpr Variable kZ(VariableId{2});

        // Whether `left <= right` is an expression, each side of the value category its type says. Each is asked
        // through a concept, since outside a template a requirement that cannot be met is an error and not an answer.
        template<typename L, typename R>
        concept ComparedByAtMost = requires { std::declval<L>() <= std::declval<R>(); };

        // Whether `left >= right` is an expression.
        template<typename L, typename R>
        concept ComparedByAtLeast = requires { std::declval<L>() >= std::declval<R>(); };

        // Whether `left == right` is an expression.
        template<typename L, typename R>
        concept ComparedForEquality = requires { std::declval<L>() == std::declval<R>(); };

        // Whether `left == right` is an expression that answers `bool`.
        template<typename L, typename R>
        concept ComparedForABool = requires {
            { std::declval<L>() == std::declval<R>() } -> std::same_as<bool>;
        };

        // Whether `left < right` is an expression.
        template<typename L, typename R>
        concept ComparedByLess = requires { std::declval<L>() < std::declval<R>(); };

        // Whether `left > right` is an expression.
        template<typename L, typename R>
        concept ComparedByGreater = requires { std::declval<L>() > std::declval<R>(); };

        // Whether `left != right` is an expression.
        template<typename L, typename R>
        concept ComparedByNotEqual = requires { std::declval<L>() != std::declval<R>(); };

        // Whether `between(lower, expression, upper)` is an expression.
        template<typename Lower, typename E, typename Upper>
        concept TakenByBetween = requires { between(std::declval<Lower>(), std::declval<E>(), std::declval<Upper>()); };

        using Closed = LinearConstraint<Variable>;
        using OpenAbove = LinearConstraint<Variable, Chain::kOpenAbove>;
        using OpenBelow = LinearConstraint<Variable, Chain::kOpenBelow>;

        // Whether `first <= expression <= last` is an expression, a chain of two `<=`.
        template<typename First, typename E, typename Last>
        concept ChainedAtMost = requires { std::declval<First>() <= std::declval<E>() <= std::declval<Last>(); };

        // Whether `first >= expression >= last` is an expression.
        template<typename First, typename E, typename Last>
        concept ChainedAtLeast = requires { std::declval<First>() >= std::declval<E>() >= std::declval<Last>(); };

        // Whether `first <= expression >= last` is an expression.
        template<typename First, typename E, typename Last>
        concept ChainedAtMostThenAtLeast =
            requires { std::declval<First>() <= std::declval<E>() >= std::declval<Last>(); };

        // Whether `first >= expression <= last` is an expression.
        template<typename First, typename E, typename Last>
        concept ChainedAtLeastThenAtMost =
            requires { std::declval<First>() >= std::declval<E>() <= std::declval<Last>(); };

        // Whether `first == expression <= last` is an expression.
        template<typename First, typename E, typename Last>
        concept ChainedEqualThenAtMost =
            requires { std::declval<First>() == std::declval<E>() <= std::declval<Last>(); };

        // Whether `first <= expression <= middle <= last` is an expression.
        template<typename First, typename E, typename Middle, typename Last>
        concept ChainedAtMostTwice =
            requires { std::declval<First>() <= std::declval<E>() <= std::declval<Middle>() <= std::declval<Last>(); };

        // A linear program has no strict inequality, and no "differs from": not between expressions, not with a
        // number, not on a constraint.
        static_assert(!ComparedByLess<Variable&, int> && !ComparedByLess<int, Variable&>);
        static_assert(!ComparedByLess<Variable&, Variable&> && !ComparedByLess<LinExpr&, Term>);
        static_assert(!ComparedByGreater<Variable&, int> && !ComparedByGreater<double, Variable&>);
        static_assert(!ComparedByGreater<Variable&, Addition<Variable, Variable>>);
        static_assert(!ComparedByNotEqual<Variable&, int> && !ComparedByNotEqual<int, Variable&>);
        static_assert(!ComparedByNotEqual<Variable&, Variable&> && !ComparedByNotEqual<LinExpr&, LinExpr&>);
        static_assert(!ComparedByLess<Closed, int> && !ComparedByGreater<Closed, int>);
        static_assert(!ComparedByLess<OpenAbove, int> && !ComparedByGreater<OpenBelow, int>);
        static_assert(!ComparedByNotEqual<Closed, int> && !ComparedByNotEqual<Closed, Closed>);
        static_assert(!ComparedByNotEqual<OpenAbove, int> && !ComparedByNotEqual<OpenBelow, int>);

        // Only `number <= expression <= number` and `number >= expression >= number` chain.
        static_assert(ChainedAtMost<int, Variable&, double> && ChainedAtLeast<double, const Variable&, int>);
        static_assert(ChainedAtMost<int, LinExpr&, int> && ChainedAtLeast<int, LinExpr, int>);
        static_assert(ChainedAtMost<int, Addition<Variable, Variable>, int>);
        // `x <= y <= 5`, `x >= y >= 2`: a comparison of two expressions is closed.
        static_assert(!ChainedAtMost<Variable&, Variable&, int> && !ChainedAtLeast<Variable&, Variable&, int>);
        static_assert(!ChainedAtMost<LinExpr&, Variable&, int> && !ChainedAtLeast<Variable&, LinExpr&, int>);
        // `x <= 5 <= 3`, `x >= 2 >= 1`, `x >= 2 <= 5`: an expression on the left of a number is closed.
        static_assert(!ChainedAtMost<Variable&, int, int> && !ChainedAtLeast<Variable&, int, int>);
        static_assert(!ChainedAtLeastThenAtMost<Variable&, int, int> && !ChainedAtMostThenAtLeast<Variable&, int, int>);
        // `0 <= x >= 5`, `5 >= x <= 7`: a chain that turns is refused.
        static_assert(!ChainedAtMostThenAtLeast<int, Variable&, int> && !ChainedAtLeastThenAtMost<int, Variable&, int>);
        // `0 <= x <= 5 <= 9`: a closed range goes no further.
        static_assert(!ChainedAtMostTwice<int, Variable&, int, int>);
        // `x == 3 <= 5` and `3 == x <= 5`: an equality is closed.
        static_assert(!ChainedEqualThenAtMost<Variable&, int, int> && !ChainedEqualThenAtMost<int, Variable&, int>);

        // A closed constraint is compared with nothing: not a number on either side, not an expression, not another
        // constraint.
        static_assert(!ComparedByAtMost<Closed, int> && !ComparedByAtLeast<Closed&, double>);
        static_assert(!ComparedByAtMost<int, Closed> && !ComparedByAtLeast<int, Closed>);
        static_assert(!ComparedByAtMost<Closed, Variable&> && !ComparedByAtLeast<Variable&, Closed>);
        static_assert(!ComparedByAtMost<Closed, Closed> && !ComparedByAtLeast<Closed, LinExpr&>);
        static_assert(!ComparedForEquality<Closed, Closed> && !ComparedForEquality<Closed, Variable&>);
        static_assert(!ComparedForEquality<Closed, int> && !ComparedForEquality<int, Closed>);
        static_assert(!ComparedByAtMost<decltype(between(0, kX, 5)), int>);
        // An open constraint is closed by a number on its open side alone.
        static_assert(ComparedByAtMost<OpenAbove, int> && ComparedByAtMost<OpenAbove&, double>);
        static_assert(ComparedByAtLeast<OpenBelow, int> && ComparedByAtLeast<const OpenBelow&, float>);
        static_assert(!ComparedByAtLeast<OpenAbove, int> && !ComparedByAtMost<OpenBelow, int>);
        static_assert(!ComparedByAtMost<int, OpenAbove> && !ComparedByAtLeast<int, OpenBelow>);
        static_assert(!ComparedByAtMost<OpenAbove, Variable&> && !ComparedByAtLeast<OpenBelow, Variable&>);
        static_assert(!ComparedByAtMost<OpenAbove, OpenAbove> && !ComparedByAtMost<Variable&, OpenAbove>);
        static_assert(!ComparedForEquality<OpenAbove, int> && !ComparedForEquality<OpenBelow, OpenBelow>);
        static_assert(!ComparedByAtMost<OpenAbove, bool> && !ComparedByAtLeast<OpenBelow, char>);

        // No expression compares for a `bool`; the values that are no expressions keep their own `==`.
        static_assert(!ComparedForABool<Variable&, Variable&> && !ComparedForABool<LinExpr&, Variable&>);
        static_assert(!ComparedForABool<Variable&, int> && !ComparedForABool<int, Term>);
        static_assert(ComparedForABool<Bounds, Bounds> && ComparedForABool<VariableId, VariableId>);

        // Two numbers are no business of the library, and neither is a `bool`, a character or a `long double`.
        static_assert(!ComparedByAtMost<Variable&, bool> && !ComparedByAtLeast<char, Variable&>);
        static_assert(!ComparedForEquality<Variable&, bool>);
        // The type is named only to refuse it.
        static_assert(!ComparedByAtMost<Variable&, long double>); // NOLINT(google-runtime-float)
        static_assert(!TakenByBetween<int, Variable&, bool> && !TakenByBetween<char, Variable&, int>);
        static_assert(!TakenByBetween<int, Closed, int> && !TakenByBetween<Variable&, Variable&, int>);

        // A move-only expression is moved into a constraint as an rvalue, and refused at the call as an lvalue, which
        // the constraint would have to copy.
        static_assert(ComparedByAtMost<MoveOnlyExpression, int> && ComparedForEquality<int, MoveOnlyExpression>);
        static_assert(ComparedByAtMost<MoveOnlyExpression, Variable&>);
        static_assert(!ComparedByAtMost<MoveOnlyExpression&, int> && !ComparedForEquality<int, MoveOnlyExpression&>);
        static_assert(!ComparedByAtLeast<Variable&, const MoveOnlyExpression&>);
        static_assert(!TakenByBetween<int, MoveOnlyExpression&, int> && TakenByBetween<int, MoveOnlyExpression, int>);
        // So is a move-only constraint at the second step of a chain: an lvalue or a `const` rvalue would be copied.
        static_assert(ComparedByAtMost<LinearConstraint<MoveOnlyExpression, Chain::kOpenAbove>, int>);
        static_assert(!ComparedByAtMost<LinearConstraint<MoveOnlyExpression, Chain::kOpenAbove>&, int>);
        static_assert(!ComparedByAtMost<const LinearConstraint<MoveOnlyExpression, Chain::kOpenAbove>, int>);
        static_assert(!ComparedByAtLeast<const LinearConstraint<MoveOnlyExpression, Chain::kOpenBelow>, int>);

        // The type each comparison gives: the expression as a node holds it, or the difference of the two sides.
        static_assert(std::same_as<decltype(kX <= 3), LinearConstraint<Variable>>);
        static_assert(std::same_as<decltype(kX >= 3), LinearConstraint<Variable>>);
        static_assert(std::same_as<decltype(3 >= kX), LinearConstraint<Variable, Chain::kOpenBelow>>);
        static_assert(std::same_as<decltype(3 <= kX), LinearConstraint<Variable, Chain::kOpenAbove>>);
        static_assert(std::same_as<decltype(3 == kX), LinearConstraint<Variable>>);
        static_assert(std::same_as<decltype(2 * kX == 1.5), LinearConstraint<Term>>);
        static_assert(std::same_as<decltype(std::declval<LinExpr&>() <= 3), LinearConstraint<LinExprView>>);
        static_assert(std::same_as<decltype(3 == std::declval<const LinExpr&>()), LinearConstraint<LinExprView>>);
        static_assert(std::same_as<decltype(std::declval<LinExpr>() >= 3), LinearConstraint<LinExpr>>);
        static_assert(std::same_as<decltype(kX <= kY), LinearConstraint<Addition<Variable, Scaled<Variable>>>>);
        static_assert(
            std::same_as<decltype(kX + 1 == kY), LinearConstraint<Addition<Shifted<Variable>, Scaled<Variable>>>>);
        static_assert(std::same_as<decltype(std::declval<LinExpr&>() >= kX),
                                   LinearConstraint<Addition<LinExprView, Scaled<Variable>>>>);
        static_assert(std::same_as<decltype(kX == std::declval<LinExpr&>()),
                                   LinearConstraint<Addition<Variable, Scaled<LinExprView>>>>);
        static_assert(std::same_as<decltype(std::declval<LinExpr&>() == std::declval<LinExpr&>()),
                                   LinearConstraint<Addition<LinExprView, Scaled<LinExprView>>>>);
        static_assert(std::same_as<decltype(std::declval<LinExpr>() <= kX),
                                   LinearConstraint<Addition<LinExpr, Scaled<Variable>>>>);
        static_assert(
            std::same_as<decltype(0 <= std::declval<LinExpr&>()), LinearConstraint<LinExprView, Chain::kOpenAbove>>);
        static_assert(
            std::same_as<decltype(0 >= std::declval<LinExpr&>()), LinearConstraint<LinExprView, Chain::kOpenBelow>>);
        static_assert(std::same_as<decltype(0 <= kX + kY <= 10), LinearConstraint<Addition<Variable, Variable>>>);
        static_assert(std::same_as<decltype(10 >= kX + kY >= 0), LinearConstraint<Addition<Variable, Variable>>>);
        static_assert(std::same_as<decltype(between(0, kX, 1.5F)), LinearConstraint<Variable>>);
        static_assert(std::same_as<decltype(between(0, std::declval<LinExpr&>(), 1)), LinearConstraint<LinExprView>>);
        static_assert(std::same_as<decltype(within(kX, Bounds::at_most(1))), LinearConstraint<Variable>>);
        static_assert(
            std::same_as<decltype(within(std::declval<LinExpr&>(), Bounds::free())), LinearConstraint<LinExprView>>);

        // The terms of `coefficient · variable`, one by one, and a constant: what a test expects an expression to
        // append.
        AppendedTerm term_of(const Variable variable, const double coefficient)
        {
            return AppendedTerm{
                .variable = variable.id(),
                .coefficient = coefficient,
            };
        }

        TEST(ComparisonTest, AnExpressionAtMostANumberIsHeldBelowIt)
        {
            const auto written = 2 * kX + kY <= 7;
            const auto reversed = 7 >= 2 * kX + kY;

            const AppendedTerms expected{
                .terms = {term_of(kX, 2.0), term_of(kY, 1.0)},
                .constant = 0.0,
            };
            EXPECT_EQ(terms_of(written.expression()), expected);
            EXPECT_EQ(written.bounds(), Bounds::at_most(7));
            EXPECT_EQ(terms_of(reversed.expression()), expected);
            EXPECT_EQ(reversed.bounds(), Bounds::at_most(7));
        }

        TEST(ComparisonTest, AnExpressionAtLeastANumberIsHeldAboveIt)
        {
            const auto written = kX - kY >= -2.5;
            const auto reversed = -2.5 <= kX - kY;

            const AppendedTerms expected{
                .terms = {term_of(kX, 1.0), term_of(kY, -1.0)},
                .constant = 0.0,
            };
            EXPECT_EQ(terms_of(written.expression()), expected);
            EXPECT_EQ(written.bounds(), Bounds::at_least(-2.5));
            EXPECT_EQ(terms_of(reversed.expression()), expected);
            EXPECT_EQ(reversed.bounds(), Bounds::at_least(-2.5));
        }

        TEST(ComparisonTest, AnExpressionEqualToANumberIsFixedAtIt)
        {
            const auto written = 3 * kZ == 4;
            const auto reversed = 4 == 3 * kZ;

            const AppendedTerms expected{
                .terms = {term_of(kZ, 3.0)},
                .constant = 0.0,
            };
            EXPECT_EQ(terms_of(written.expression()), expected);
            EXPECT_EQ(written.bounds(), Bounds::equal(4));
            EXPECT_EQ(terms_of(reversed.expression()), expected);
            EXPECT_EQ(reversed.bounds(), Bounds::equal(4));
        }

        TEST(ComparisonTest, TheExpressionKeepsItsConstantBesideANumber)
        {
            const auto at_most = 2 * kX + 3 <= 10;
            const auto at_least = 1 <= kY - 4;
            const auto equal = 5 - kZ == 0;

            EXPECT_EQ(terms_of(at_most.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 2.0)},
                          .constant = 3.0,
                      }));
            EXPECT_EQ(at_most.bounds(), Bounds::at_most(10));
            EXPECT_EQ(terms_of(at_least.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kY, 1.0)},
                          .constant = -4.0,
                      }));
            EXPECT_EQ(at_least.bounds(), Bounds::at_least(1));
            EXPECT_EQ(terms_of(equal.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kZ, -1.0)},
                          .constant = 5.0,
                      }));
            EXPECT_EQ(equal.bounds(), Bounds::equal(0));
        }

        TEST(ComparisonTest, AnInfiniteNumberOnTheFreeSideIsNoBound)
        {
            EXPECT_EQ((kX <= kInfinity).bounds(), Bounds::free());
            EXPECT_EQ((kX >= -kInfinity).bounds(), Bounds::free());
            EXPECT_EQ((-kInfinity <= kX).bounds(), Bounds::free());
            EXPECT_EQ((kInfinity >= kX).bounds(), Bounds::free());
        }

        TEST(ComparisonTest, TwoExpressionsAtMostGiveTheirDifferenceAtMostZero)
        {
            const auto constraint = 2 * kX + 3 <= kY - 1;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 2.0), term_of(kY, -1.0)},
                          .constant = 4.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::at_most(0));
        }

        TEST(ComparisonTest, TwoExpressionsAtLeastGiveTheirDifferenceAtLeastZero)
        {
            const auto constraint = kX >= 2 * kY + kZ;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, -2.0), term_of(kZ, -1.0)},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::at_least(0));
        }

        TEST(ComparisonTest, TwoExpressionsEqualGiveTheirDifferenceEqualToZero)
        {
            const auto constraint = kX + 1 == kY;
            const auto reversed = kY == kX + 1;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, -1.0)},
                          .constant = 1.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::equal(0));
            // The left side stays on the left: `y == x + 1` is `y - x - 1 == 0`.
            EXPECT_EQ(terms_of(reversed.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kY, 1.0), term_of(kX, -1.0)},
                          .constant = -1.0,
                      }));
            EXPECT_EQ(reversed.bounds(), Bounds::equal(0));
        }

        TEST(ComparisonTest, ALinExprOnEitherSideKeepsItsSide)
        {
            const LinExpr load(2 * kX + 1);

            const auto left_at_most = load <= kY;
            const auto right_at_most = kY <= load;
            const auto left_equal = load == kY;
            const auto right_equal = kY == load;
            const auto both = load >= load;

            const AppendedTerms load_less_y{
                .terms = {term_of(kX, 2.0), term_of(kY, -1.0)},
                .constant = 1.0,
            };
            const AppendedTerms y_less_load{
                .terms = {term_of(kY, 1.0), term_of(kX, -2.0)},
                .constant = -1.0,
            };
            EXPECT_EQ(terms_of(left_at_most.expression()), load_less_y);
            EXPECT_EQ(terms_of(right_at_most.expression()), y_less_load);
            EXPECT_EQ(terms_of(left_equal.expression()), load_less_y);
            EXPECT_EQ(terms_of(right_equal.expression()), y_less_load);
            EXPECT_EQ(terms_of(both.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 2.0), term_of(kX, -2.0)},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(left_equal.bounds(), Bounds::equal(0));
            EXPECT_EQ(both.bounds(), Bounds::at_least(0));
        }

        TEST(ComparisonTest, AConstraintOfALinExprLvalueViewsIt)
        {
            LinExpr load(kX);
            const auto constraint = load <= 4;

            load += kY;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, 1.0)},
                          .constant = 0.0,
                      }));
        }

        TEST(ComparisonTest, AConstraintOfALinExprRvalueOwnsIt)
        {
            LinExpr load(kX);
            const auto constraint = std::move(load) <= kY;

            load = LinExpr(kZ); // NOLINT(bugprone-use-after-move): a moved-from LinExpr is assigned anew.

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, -1.0)},
                          .constant = 0.0,
                      }));
        }

        TEST(ComparisonTest, AConstraintOfALazySumWalksTheRange)
        {
            const std::vector<Variable> variables = {kX, kY, kZ};

            const auto constraint = sum(variables) <= 2;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, 1.0), term_of(kZ, 1.0)},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::at_most(2));
        }

        TEST(ComparisonTest, ARangeIsWrittenAsMathematicsWritesIt)
        {
            const auto rising = 0 <= kX + kY <= 10;
            const auto falling = 10 >= kX + kY >= 0;
            const auto ranged = between(0, kX + kY, 10);

            const AppendedTerms expected{
                .terms = {term_of(kX, 1.0), term_of(kY, 1.0)},
                .constant = 0.0,
            };
            EXPECT_EQ(terms_of(rising.expression()), expected);
            EXPECT_EQ(terms_of(falling.expression()), expected);
            EXPECT_EQ(terms_of(ranged.expression()), expected);
            EXPECT_EQ(rising.bounds(), Bounds::between(0, 10));
            EXPECT_EQ(falling.bounds(), Bounds::between(0, 10));
            EXPECT_EQ(ranged.bounds(), Bounds::between(0, 10));
        }

        TEST(ComparisonTest, ARangeWhoseLowerEndIsAboveItsUpperIsEmpty)
        {
            const auto written = 5 <= kX <= 2;
            const auto ranged = between(5, kX, 2);

            EXPECT_TRUE(written.bounds().is_empty());
            EXPECT_EQ(written.bounds(), Bounds::between(5, 2));
            EXPECT_EQ(ranged.bounds(), Bounds::between(5, 2));
        }

        TEST(ComparisonTest, TheFirstStepOfAChainIsAWholeConstraint)
        {
            const auto at_least = 2 <= kX;
            const auto at_most = 5 >= kX;

            EXPECT_EQ(terms_of(at_least.expression()), terms_of(kX));
            EXPECT_EQ(at_least.bounds(), Bounds::at_least(2));
            EXPECT_EQ(terms_of(at_most.expression()), terms_of(kX));
            EXPECT_EQ(at_most.bounds(), Bounds::at_most(5));
        }

        TEST(ComparisonTest, TheSecondStepOfAChainSetsTheOpenEnd)
        {
            EXPECT_EQ((-1 <= kX <= 4.5).bounds(), Bounds::between(-1, 4.5));
            EXPECT_EQ((4.5 >= kX >= -1).bounds(), Bounds::between(-1, 4.5));
            // An infinite number leaves the end open, as it would be written alone.
            EXPECT_EQ((1 <= kX <= kInfinity).bounds(), Bounds::at_least(1));
            EXPECT_EQ((-kInfinity <= kX <= 1).bounds(), Bounds::at_most(1));
            EXPECT_EQ((1 >= kX >= -kInfinity).bounds(), Bounds::at_most(1));
        }

        TEST(ComparisonTest, AChainKeepsItsExpression)
        {
            LinExpr owned(kX - 2);
            const auto constraint = 0 <= std::move(owned) <= 4;
            const auto open = 1 <= kY;
            const auto closed = open <= 3;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0)},
                          .constant = -2.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::between(0, 4));
            EXPECT_EQ(terms_of(closed.expression()), terms_of(kY));
            EXPECT_EQ(closed.bounds(), Bounds::between(1, 3));
            // The constraint closed as an lvalue is copied, and unchanged.
            EXPECT_EQ(open.bounds(), Bounds::at_least(1));
        }

        TEST(ComparisonTest, WithinIsTheExpressionWithinBoundsThatAreData)
        {
            const Bounds capacity = Bounds::between(1.0, 3.0);

            const auto constraint = within(kX + 2 * kY, capacity);

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, 2.0)},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(constraint.bounds(), capacity);
        }

        TEST(ComparisonTest, WithinOfALinExprLvalueViewsIt)
        {
            LinExpr load(kX);
            const auto constraint = within(load, Bounds::at_least(2.0));

            load += 3 * kY;

            EXPECT_EQ(terms_of(constraint.expression()).terms.size(), std::size_t{2});
            EXPECT_EQ(constraint.bounds(), Bounds::at_least(2.0));
        }

        TEST(ComparisonTest, BetweenOfALinExprLvalueViewsIt)
        {
            LinExpr load(kX);
            const auto constraint = between(1, load, 2);

            load += 3 * kY;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kX, 1.0), term_of(kY, 3.0)},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::between(1, 2));
        }

        TEST(ComparisonTest, ABinaryVariableAndALiteralCompareAsExpressions)
        {
            const BinaryVariable open(VariableId{3});

            // The parentheses tell GCC the negation is meant to apply to the literal alone.
            const auto constraint = (!open) <= kX;

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {term_of(Variable(VariableId{3}), -1.0), term_of(kX, -1.0)},
                          .constant = 1.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::at_most(0));
        }

#if HYLIX_ASSERTIONS_ON
        // A number that is not a number, which the preconditions refuse.
        constexpr double kNan = std::numeric_limits<double>::quiet_NaN();

        TEST(ComparisonDeathTest, AtMostANumberThatIsNanOrMinusInfinityEndsTheProgram)
        {
            const LinExpr load(kX);

            EXPECT_DEATH(static_cast<void>(kX <= kNan), "called `operator<=` with upper bound nan");
            EXPECT_DEATH(static_cast<void>(kX <= -kInfinity), "called `operator<=` with upper bound -inf");
            EXPECT_DEATH(static_cast<void>(load <= kNan), "called `operator<=` with upper bound nan");
            EXPECT_DEATH(static_cast<void>(kNan >= kX), "called `operator>=` with upper bound nan");
            EXPECT_DEATH(static_cast<void>(-kInfinity >= load), "called `operator>=` with upper bound -inf");
        }

        TEST(ComparisonDeathTest, AtLeastANumberThatIsNanOrInfinityEndsTheProgram)
        {
            const LinExpr load(kX);

            EXPECT_DEATH(static_cast<void>(kX >= kNan), "called `operator>=` with lower bound nan");
            EXPECT_DEATH(static_cast<void>(load >= kInfinity), "called `operator>=` with lower bound inf");
            EXPECT_DEATH(static_cast<void>(kNan <= kX), "called `operator<=` with lower bound nan");
            EXPECT_DEATH(static_cast<void>(kInfinity <= load), "called `operator<=` with lower bound inf");
        }

        TEST(ComparisonDeathTest, EqualToANumberThatIsNotFiniteEndsTheProgram)
        {
            const LinExpr load(kX);

            EXPECT_DEATH(static_cast<void>(kX == kNan), "called `operator==` with value nan");
            EXPECT_DEATH(static_cast<void>(load == kInfinity), "called `operator==` with value inf");
            EXPECT_DEATH(static_cast<void>(-kInfinity == kX), "called `operator==` with value -inf");
            EXPECT_DEATH(static_cast<void>(kNan == load), "called `operator==` with value nan");
        }

        TEST(ComparisonDeathTest, TheSecondStepOfAChainWithANumberThatIsNanOrTheWrongInfinityEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(0 <= kX <= kNan), "called `operator<=` with upper bound nan");
            EXPECT_DEATH(static_cast<void>(0 <= kX <= -kInfinity), "called `operator<=` with upper bound -inf");
            EXPECT_DEATH(static_cast<void>(0 >= kX >= kNan), "called `operator>=` with lower bound nan");
            EXPECT_DEATH(static_cast<void>(0 >= kX >= kInfinity), "called `operator>=` with lower bound inf");
        }

        TEST(ComparisonDeathTest, BetweenOfANumberThatIsNanOrTheWrongInfinityEndsTheProgram)
        {
            const LinExpr load(kX);

            EXPECT_DEATH(static_cast<void>(between(kNan, kX, 1)), "called `between` with lower bound nan");
            EXPECT_DEATH(static_cast<void>(between(kInfinity, kX, kInfinity)), "called `between` with lower bound inf");
            EXPECT_DEATH(static_cast<void>(between(0, load, kNan)), "called `between` with upper bound nan");
            EXPECT_DEATH(static_cast<void>(between(0, kX, -kInfinity)), "called `between` with upper bound -inf");
        }
#endif

    } // namespace
} // namespace hylix
