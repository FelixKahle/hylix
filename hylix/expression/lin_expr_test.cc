// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <ranges>
#include <span>
#include <sstream>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/weighted_sum.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/counting_new.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    namespace
    {

        using ::hylix::testing::Allocations;
        using ::hylix::testing::allocations_on_this_thread;
        using ::hylix::testing::AppendedTerm;
        using ::hylix::testing::AppendedTerms;
        using ::hylix::testing::terms_of;

        static_assert(LinearExpression<LinExpr> && TermSink<LinExpr>);
        static_assert(LinearExpression<LinExprView>);
        static_assert(std::ranges::contiguous_range<LinExpr> && std::ranges::sized_range<LinExpr>);
        static_assert(std::same_as<std::ranges::range_value_t<LinExpr>, Term>);
        // A term is changed by appending and by `canonicalize` alone: the range is read-only.
        static_assert(std::same_as<std::ranges::range_reference_t<LinExpr>, const Term&>);
        static_assert(!std::ranges::view<LinExpr> && !std::ranges::borrowed_range<LinExpr>);
        static_assert(std::copyable<LinExpr> && std::movable<LinExpr>);
        static_assert(std::formattable<LinExpr, char>);
        // Made from an expression only when asked to.
        static_assert(std::is_constructible_v<LinExpr, Variable>);
        static_assert(!std::is_convertible_v<Variable, LinExpr>);
        static_assert(!std::is_convertible_v<Term, LinExpr>);

        // A view reads and is copyable, a pointer wide.
        static_assert(std::is_trivially_copyable_v<LinExprView> && sizeof(LinExprView) == sizeof(void*));

        // A `LinExpr` lvalue is viewed by a node; an rvalue is moved into it.
        static_assert(std::same_as<HeldAs<LinExpr&>, LinExprView>);
        static_assert(std::same_as<HeldAs<const LinExpr&>, LinExprView>);
        static_assert(std::same_as<HeldAs<LinExpr>, LinExpr>);
        static_assert(std::same_as<HeldAs<LinExpr&&>, LinExpr>);
        static_assert(std::same_as<HeldAs<LinExprView&>, LinExprView>);

        // Whether `left == right` is an expression that answers `bool`.
        template<typename L, typename R>
        concept ComparedForABool = requires(const L& left, const R& right) {
            { left == right } -> std::same_as<bool>;
        };

        static_assert(!ComparedForABool<LinExpr, LinExpr>);
        static_assert(!ComparedForABool<LinExprView, LinExprView>);

        // What holds only values is appended straight on; what holds a view, a `LinExpr` or a range is staged.
        static_assert(holds_only_values<Addition<Scaled<Term>, Shifted<BinaryVariable>>>());
        static_assert(!holds_only_values<LinExpr>() && !holds_only_values<LinExprView>());
        static_assert(!holds_only_values<Addition<Variable, Scaled<LinExprView>>>());
        static_assert(!holds_only_values<Summation<std::span<const Variable>, std::identity>>());

        // An expression the library does not know, which says nothing of how it reads.
        class Unknown
        {
        public:
            template<typename Sink>
                requires(TermSink<Sink>)
            void append_to(Sink& sink, const double scale) const
            {
                sink.add_term(VariableId{7}, scale);
            }
        };

        constexpr Variable kX(VariableId{0});
        constexpr Variable kY(VariableId{1});
        constexpr Variable kZ(VariableId{2});

        // The list of `coefficient · variable` pairs and the constant, as an expression appends them.
        AppendedTerms terms(std::vector<AppendedTerm> terms, const double constant)
        {
            return AppendedTerms{
                .terms = std::move(terms),
                .constant = constant,
            };
        }

        // `2 x - y + 5`, built by the sink's own calls.
        LinExpr two_x_less_y_plus_five()
        {
            LinExpr expression;
            expression.add_term(kX.id(), 2.0);
            expression.add_term(kY.id(), -1.0);
            expression.add_constant(5.0);
            return expression;
        }

        TEST(LinExprTest, ADefaultExpressionIsEmptyAndZero)
        {
            const LinExpr expression;

            EXPECT_TRUE(expression.empty());
            EXPECT_EQ(expression.size(), 0U);
            EXPECT_EQ(expression.constant(), 0.0);
            EXPECT_TRUE(expression.terms().empty());
            EXPECT_EQ(terms_of(expression), terms({}, 0.0));
        }

        TEST(LinExprTest, TheSinkCallsKeepEveryTermInOrderAndAddUpTheConstant)
        {
            LinExpr expression;
            expression.add_term(kX.id(), 2.0);
            expression.add_constant(1.5);
            expression.add_term(kX.id(), -3.0);
            expression.add_constant(2.0);

            // Nothing is merged: a variable may stand in two terms.
            EXPECT_EQ(expression.size(), 2U);
            EXPECT_FALSE(expression.empty());
            EXPECT_EQ(expression.constant(), 3.5);
            EXPECT_EQ(expression.terms()[1].coefficient(), -3.0);
            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kX.id(), .coefficient = -3.0},
                          },
                          3.5));
        }

        TEST(LinExprTest, AnExpressionIsMadeFromAnyExpression)
        {
            const LinExpr expression(
                Shifted<Addition<Variable, Term>>(Addition<Variable, Term>(kZ, Term(kX.id(), -2.0)), 4.0));

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kZ.id(), .coefficient = 1.0},
                              {.variable = kX.id(), .coefficient = -2.0},
                          },
                          4.0));
        }

        TEST(LinExprTest, AnExpressionIsARangeOfItsTerms)
        {
            const LinExpr expression = two_x_less_y_plus_five();

            std::vector<VariableId> variables;
            for (const Term term : expression)
            {
                variables.push_back(term.variable());
            }

            EXPECT_EQ(variables, (std::vector<VariableId>{kX.id(), kY.id()}));
            EXPECT_EQ(std::ranges::max(expression, {}, &Term::coefficient).variable(), kX.id());
            EXPECT_EQ(std::ranges::size(expression), 2U);
            EXPECT_EQ(std::ranges::data(expression), expression.terms().data());
        }

        TEST(LinExprTest, AnExpressionAppendsItsTermsAndItsConstantScaled)
        {
            const LinExpr expression = two_x_less_y_plus_five();
            AppendedTerms appended;

            expression.append_to(appended, -2.0);

            EXPECT_EQ(appended,
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = -4.0},
                              {.variable = kY.id(), .coefficient = 2.0},
                          },
                          -10.0));
        }

        TEST(LinExprTest, AddingAnExpressionAppendsIt)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression += Shifted<Term>(Term(kZ.id(), 3.0), -1.0);

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kZ.id(), .coefficient = 3.0},
                          },
                          4.0));
        }

        TEST(LinExprTest, SubtractingAnExpressionAppendsItsNegation)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression -= Shifted<Term>(Term(kZ.id(), 3.0), -1.0);

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kZ.id(), .coefficient = -3.0},
                          },
                          6.0));
        }

        TEST(LinExprTest, AddingAndSubtractingANumberMovesTheConstant)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression += 2;
            expression -= 0.5F;

            EXPECT_EQ(expression.constant(), 6.5);
            EXPECT_EQ(expression.size(), 2U);
        }

        TEST(LinExprTest, MultiplyingAndDividingScaleEveryTermAndTheConstant)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression *= 3;
            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 6.0},
                              {.variable = kY.id(), .coefficient = -3.0},
                          },
                          15.0));

            expression /= 2.0;
            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 3.0},
                              {.variable = kY.id(), .coefficient = -1.5},
                          },
                          7.5));
        }

        TEST(LinExprTest, ClearEmptiesTheExpressionAndKeepsItsCapacity)
        {
            LinExpr expression = two_x_less_y_plus_five();
            expression.reserve(8);

            expression.clear();
            EXPECT_TRUE(expression.empty());
            EXPECT_EQ(expression.constant(), 0.0);

            const Allocations before = allocations_on_this_thread();
            for (std::size_t variable = 0; variable < 8; ++variable)
            {
                expression.add_term(VariableId{variable}, 1.0);
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(expression.size(), 8U);
        }

        TEST(LinExprTest, AppendingAnInlineExpressionWithinCapacityAllocatesNothing)
        {
            LinExpr expression;
            expression.reserve(6);
            const Addition<Addition<Variable, Term>, Shifted<Scaled<Literal>>> inline_expression(
                Addition<Variable, Term>(kX, Term(kY.id(), 2.0)),
                Shifted<Scaled<Literal>>(Scaled<Literal>(!BinaryVariable(kZ.id()), 3.0), 1.0));

            const Allocations before = allocations_on_this_thread();
            expression += inline_expression;
            expression -= inline_expression;
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(expression.size(), 6U);
        }

        TEST(LinExprTest, AnExpressionAddedToItselfDoubles)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression += expression;

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                          },
                          10.0));
        }

        TEST(LinExprTest, AnExpressionLessItselfIsZero)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression -= expression;

            LinExpr canonical = expression;
            canonical.canonicalize();
            EXPECT_EQ(terms_of(canonical), terms({}, 0.0));
        }

        TEST(LinExprTest, AnExpressionAddedToTwiceItselfTriples)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression += Scaled<LinExprView>(LinExprView(expression), 2.0);

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 4.0},
                              {.variable = kY.id(), .coefficient = -2.0},
                          },
                          15.0));
        }

        TEST(LinExprTest, AnExpressionThatReadsItsTargetTwiceReadsItAsItWasBefore)
        {
            LinExpr expression = two_x_less_y_plus_five();

            // `e += 2 e - e` is `e += e`: both readings see `e` as it stood before the appending.
            expression += Addition<Scaled<LinExprView>, Scaled<LinExprView>>(
                Scaled<LinExprView>(LinExprView(expression), 2.0), Scaled<LinExprView>(LinExprView(expression), -1.0));

            LinExpr canonical = expression;
            canonical.canonicalize();
            EXPECT_EQ(terms_of(canonical),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 4.0},
                              {.variable = kY.id(), .coefficient = -2.0},
                          },
                          10.0));
        }

        TEST(LinExprTest, AnExpressionThatReadsItsTargetAfterAppendingReadsItAsItWasBefore)
        {
            LinExpr expression = two_x_less_y_plus_five();

            // `e += z + e` reads `e` after `z` was appended to it, and sees `e` without `z`.
            expression += Addition<Variable, LinExprView>(kZ, LinExprView(expression));

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kZ.id(), .coefficient = 1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                          },
                          10.0));
        }

        TEST(LinExprTest, AnExpressionTheLibraryDoesNotKnowIsAppendedAsItReads)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression += Unknown{};
            expression -= Unknown{};

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = VariableId{7}, .coefficient = 1.0},
                              {.variable = VariableId{7}, .coefficient = -1.0},
                          },
                          5.0));
        }

        TEST(LinExprTest, AssigningAnExpressionReplacesTheTermsAndTheConstant)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression = Shifted<Variable>(kZ, -2.0);

            EXPECT_EQ(terms_of(expression), terms({{.variable = kZ.id(), .coefficient = 1.0}}, -2.0));
        }

        TEST(LinExprTest, AssigningAnExpressionThatReadsTheTargetReadsItAsItWasBefore)
        {
            LinExpr expression = two_x_less_y_plus_five();

            // `e = z + e`, whose reading of `e` comes after the `z`.
            expression = Addition<Variable, LinExprView>(kZ, LinExprView(expression));

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kZ.id(), .coefficient = 1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                          },
                          5.0));
        }

        TEST(LinExprTest, AssigningTheTargetPlusARestAppendsTheRestInPlace)
        {
            LinExpr total;
            constexpr std::size_t kSteps = 1'000;
            total.reserve(kSteps);

            // `total = total + x[i]`: with the capacity reserved, a thousand steps allocate nothing, so none copies
            // the expression.
            const Allocations before = allocations_on_this_thread();
            for (std::size_t step = 0; step < kSteps; ++step)
            {
                total = Addition<LinExprView, Variable>(LinExprView(total), Variable(VariableId{step}));
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            ASSERT_EQ(total.size(), kSteps);
            for (std::size_t step = 0; step < kSteps; ++step)
            {
                EXPECT_EQ(total.terms()[step].variable(), VariableId{step});
                EXPECT_EQ(total.terms()[step].coefficient(), 1.0);
            }
        }

        TEST(LinExprTest, AssigningAnotherExpressionPlusARestBuildsANewExpression)
        {
            const LinExpr other = two_x_less_y_plus_five();
            LinExpr expression;
            expression.add_term(kZ.id(), 9.0);

            expression = Addition<LinExprView, Variable>(LinExprView(other), kZ);

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kZ.id(), .coefficient = 1.0},
                          },
                          5.0));
        }

        TEST(LinExprTest, AssigningTheTargetPlusARestThatReadsItReadsItAsItWasBefore)
        {
            LinExpr expression = two_x_less_y_plus_five();

            // `e = e + (z + e)`.
            expression = Addition<LinExprView, Addition<Variable, LinExprView>>(
                LinExprView(expression), Addition<Variable, LinExprView>(kZ, LinExprView(expression)));

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kZ.id(), .coefficient = 1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                          },
                          10.0));
        }

        TEST(LinExprTest, AViewAppendsTheExpressionAsItStandsWhenAppended)
        {
            LinExpr expression = two_x_less_y_plus_five();
            const LinExprView view(expression);

            expression.add_term(kZ.id(), 4.0);

            EXPECT_TRUE(view.is_view_of(expression));
            EXPECT_FALSE(view.is_view_of(LinExpr{}));
            EXPECT_EQ(terms_of(view), terms_of(expression));
        }

        TEST(LinExprTest, CanonicalizeMergesTheTermsOfAVariableAndSortsThem)
        {
            LinExpr expression;
            expression.add_term(kZ.id(), 1.0);
            expression.add_term(kX.id(), 2.0);
            expression.add_term(kZ.id(), 0.5);
            expression.add_term(kY.id(), -1.0);
            expression.add_constant(3.0);
            EXPECT_FALSE(expression.is_canonical());

            expression.canonicalize();

            EXPECT_TRUE(expression.is_canonical());
            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kZ.id(), .coefficient = 1.5},
                          },
                          3.0));
        }

        TEST(LinExprTest, CanonicalizeDropsTermsThatCancel)
        {
            LinExpr expression;
            expression.add_term(kY.id(), 2.0);
            expression.add_term(kX.id(), 1.0);
            expression.add_term(kY.id(), -2.0);
            expression.add_term(kZ.id(), 0.0);

            expression.canonicalize();

            EXPECT_TRUE(expression.is_canonical());
            EXPECT_EQ(terms_of(expression), terms({{.variable = kX.id(), .coefficient = 1.0}}, 0.0));
        }

        TEST(LinExprTest, CanonicalizeKeepsACanonicalExpressionAsItIs)
        {
            LinExpr expression = two_x_less_y_plus_five();
            EXPECT_TRUE(expression.is_canonical());

            expression.canonicalize();

            EXPECT_EQ(terms_of(expression), terms_of(two_x_less_y_plus_five()));
        }

        TEST(LinExprTest, AnExpressionIsCanonicalWhereItsVariablesAscendStrictlyWithNoZero)
        {
            LinExpr repeated;
            repeated.add_term(kX.id(), 1.0);
            repeated.add_term(kX.id(), 1.0);
            LinExpr descending;
            descending.add_term(kY.id(), 1.0);
            descending.add_term(kX.id(), 1.0);
            LinExpr zero;
            zero.add_term(kX.id(), 0.0);

            EXPECT_TRUE(LinExpr{}.is_canonical());
            EXPECT_FALSE(repeated.is_canonical());
            EXPECT_FALSE(descending.is_canonical());
            EXPECT_FALSE(zero.is_canonical());
        }

        // One case of the text of an expression: the expression and the text it prints as.
        struct TextCase
        {
            LinExpr expression;
            const char* text;
        };

        TEST(LinExprTest, AnExpressionPrintsItsTermsAndItsConstantWithTheirSigns)
        {
            LinExpr negative_first;
            negative_first.add_term(kX.id(), -2.0);
            negative_first.add_term(kY.id(), 3.0);
            negative_first.add_constant(-5.0);
            LinExpr constant_only;
            constant_only.add_constant(-1.5);
            LinExpr no_constant;
            no_constant.add_term(kZ.id(), 0.5);
            LinExpr nameless;
            nameless.add_term(VariableId{}, 1.0);
            LinExpr minus_one_first;
            minus_one_first.add_term(kX.id(), -1.0);
            minus_one_first.add_term(kY.id(), 1.0);
            minus_one_first.add_term(kZ.id(), -2.0);
            LinExpr ones_later;
            ones_later.add_term(kX.id(), 0.5);
            ones_later.add_term(kY.id(), 1.0);
            ones_later.add_term(kZ.id(), -1.0);

            const std::vector<TextCase> cases = {
                {.expression = two_x_less_y_plus_five(), .text = "2 variable 0 - variable 1 + 5"},
                {.expression = negative_first, .text = "-2 variable 0 + 3 variable 1 - 5"},
                {.expression = constant_only, .text = "-1.5"},
                {.expression = no_constant, .text = "0.5 variable 2"},
                {.expression = nameless, .text = "no variable"},
                {.expression = minus_one_first, .text = "-variable 0 + variable 1 - 2 variable 2"},
                {.expression = ones_later, .text = "0.5 variable 0 + variable 1 - variable 2"},
                {.expression = LinExpr{}, .text = "0"},
            };
            for (const TextCase& text_case : cases)
            {
                EXPECT_EQ(absl::StrCat(text_case.expression), text_case.text);
            }
        }

        TEST(LinExprTest, AnExpressionPrintsTheSameTextThroughEachWay)
        {
            const LinExpr expression = two_x_less_y_plus_five();
            std::ostringstream stream;
            stream << expression;

            EXPECT_EQ(absl::StrCat(expression), "2 variable 0 - variable 1 + 5");
            EXPECT_EQ(std::format("{}", expression), "2 variable 0 - variable 1 + 5");
            EXPECT_EQ(std::format("{:*^35}", expression), "***2 variable 0 - variable 1 + 5***");
            EXPECT_EQ(stream.str(), "2 variable 0 - variable 1 + 5");
        }

        TEST(LinExprTest, StdFormatPrintsARangeOfExpressions)
        {
            const std::vector<LinExpr> expressions = {two_x_less_y_plus_five(), LinExpr{}};

            EXPECT_EQ(std::format("{}", expressions), "[2 variable 0 - variable 1 + 5, 0]");
        }

        // Each test of reading the target starts from `2 x - y + 5` with no spare capacity, so that an appending that
        // read the terms while it grew them would read freed memory, which AddressSanitizer reports.

        TEST(LinExprReadingTest, AnExpressionPlusThreeTimesItselfAndAVariableReadsItAsItWasBefore)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression += 3 * (expression + kX) + 1;

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 6.0},
                              {.variable = kY.id(), .coefficient = -3.0},
                              {.variable = kX.id(), .coefficient = 3.0},
                          },
                          21.0));
        }

        TEST(LinExprReadingTest, TheSumOfItsOwnTermsIsAddedOnce)
        {
            LinExpr by_range = two_x_less_y_plus_five();
            LinExpr by_span = two_x_less_y_plus_five();

            by_range += sum(by_range);
            by_span += sum(by_span.terms());

            const AppendedTerms expected = terms(
                {
                    {.variable = kX.id(), .coefficient = 2.0},
                    {.variable = kY.id(), .coefficient = -1.0},
                    {.variable = kX.id(), .coefficient = 2.0},
                    {.variable = kY.id(), .coefficient = -1.0},
                },
                5.0);
            EXPECT_EQ(terms_of(by_range), expected);
            EXPECT_EQ(terms_of(by_span), expected);
        }

        TEST(LinExprReadingTest, AWeightedSumOfItsOwnTermsIsAddedOnce)
        {
            LinExpr expression = two_x_less_y_plus_five();
            const std::vector<double> weights = {3.0, -1.0};

            expression += dot(weights, expression);

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 6.0},
                              {.variable = kY.id(), .coefficient = 1.0},
                          },
                          5.0));
        }

        TEST(LinExprReadingTest, AFilterOverItsOwnTermsIsAddedOnce)
        {
            LinExpr expression = two_x_less_y_plus_five();
            const auto positive = [](const Term& term)
            {
                return term.coefficient() > 0.0;
            };

            expression += sum(expression | std::views::filter(positive));

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                          },
                          5.0));
        }

        TEST(LinExprReadingTest, ATransformOverItsOwnTermsIsAddedOnce)
        {
            LinExpr expression = two_x_less_y_plus_five();
            const auto doubled = [](const Term& term)
            {
                return 2 * term;
            };

            expression += sum(expression | std::views::transform(doubled));

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 4.0},
                              {.variable = kY.id(), .coefficient = -2.0},
                          },
                          5.0));
        }

        TEST(LinExprReadingTest, AssigningItselfPlusTheSumOfItsTermsAddsThemOnce)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression = expression + sum(expression.terms());

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                          },
                          5.0));
        }

        TEST(LinExprReadingTest, AssigningItselfPlusItselfLessAVariableReadsItAsItWasBefore)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression = expression + (expression - kX);

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                              {.variable = kX.id(), .coefficient = -1.0},
                          },
                          10.0));
        }

        TEST(LinExprReadingTest, AssigningAVariablePlusItselfPutsTheVariableFirst)
        {
            LinExpr expression = two_x_less_y_plus_five();

            expression = kZ + expression;

            EXPECT_EQ(terms_of(expression),
                      terms(
                          {
                              {.variable = kZ.id(), .coefficient = 1.0},
                              {.variable = kX.id(), .coefficient = 2.0},
                              {.variable = kY.id(), .coefficient = -1.0},
                          },
                          5.0));
        }

        TEST(LinExprReadingTest, ATargetThatIsNotTheFirstOfTheRangeReadsItselfAsItWasBefore)
        {
            std::vector<LinExpr> rows(2);
            rows[0].add_term(kX.id(), 1.0);
            rows[0].add_constant(1.0);
            rows[1].add_term(kY.id(), 1.0);
            rows[1].add_constant(2.0);

            rows[1] += sum(rows);

            EXPECT_EQ(terms_of(rows[1]),
                      terms(
                          {
                              {.variable = kY.id(), .coefficient = 1.0},
                              {.variable = kX.id(), .coefficient = 1.0},
                              {.variable = kY.id(), .coefficient = 1.0},
                          },
                          5.0));
        }

        TEST(LinExprTest, AMovedFromExpressionIsEmpty)
        {
            LinExpr moved_from = two_x_less_y_plus_five();
            LinExpr assigned_from = two_x_less_y_plus_five();

            const LinExpr taken(std::move(moved_from));
            LinExpr assigned;
            assigned = std::move(assigned_from);

            // NOLINTBEGIN(bugprone-use-after-move): what a moved-from expression holds is what is tested.
            EXPECT_TRUE(moved_from.empty());
            EXPECT_EQ(moved_from.constant(), 0.0);
            EXPECT_TRUE(assigned_from.empty());
            EXPECT_EQ(assigned_from.constant(), 0.0);
            // NOLINTEND(bugprone-use-after-move)
            EXPECT_EQ(terms_of(taken), terms_of(two_x_less_y_plus_five()));
            EXPECT_EQ(terms_of(assigned), terms_of(two_x_less_y_plus_five()));
        }

        TEST(LinExprTest, AssigningAnInlineExpressionRepeatedlyAllocatesNothingOnceGrown)
        {
            LinExpr row;
            row = 2 * kX + kY;

            const Allocations before = allocations_on_this_thread();
            for (int step = 0; step < 100; ++step)
            {
                row = 2 * kX + kY;
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(terms_of(row), terms_of(2 * kX + kY));
        }

        TEST(LinExprTest, AStagedAppendRepeatedlyAllocatesNothingOnceGrown)
        {
            const std::vector<Variable> variables = {kX, kY, kZ};
            LinExpr row;
            row += sum(variables);

            const Allocations before = allocations_on_this_thread();
            for (int step = 0; step < 100; ++step)
            {
                row.clear();
                row += sum(variables);
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(terms_of(row), terms_of(kX + kY + kZ));
        }

        TEST(LinExprTest, ARepeatedStagedAssignmentStopsAllocatingAfterTwoRounds)
        {
            const std::vector<Variable> variables = {kX, kY, kZ};
            LinExpr row;

            // The first round grows the second buffer, which the swap makes the terms; the second grows the buffer
            // the swap handed back.
            row = sum(variables);
            const Allocations before_second = allocations_on_this_thread();
            row = sum(variables);
            const Allocations after_second = allocations_on_this_thread();
            for (int step = 0; step < 100; ++step)
            {
                row = sum(variables);
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_NE(after_second - before_second, Allocations{});
            EXPECT_EQ(after - after_second, Allocations{});
            EXPECT_EQ(terms_of(row), terms_of(kX + kY + kZ));
        }

        TEST(LinExprTest, LoopsOfTheTargetPlusARestAllocateNothingWithinCapacity)
        {
            constexpr std::size_t kSteps = 1'000;
            LinExpr one;
            LinExpr two;
            LinExpr shifted;
            one.reserve(kSteps);
            two.reserve(2 * kSteps);
            shifted.reserve(kSteps);

            const Allocations before = allocations_on_this_thread();
            for (std::size_t step = 0; step < kSteps; ++step)
            {
                const Variable x(VariableId{step});
                const Variable y(VariableId{kSteps + step});
                one = one + x;
                two = two + x + y;
                shifted = shifted + 3 * x + 1;
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            ASSERT_EQ(one.size(), kSteps);
            ASSERT_EQ(two.size(), 2 * kSteps);
            ASSERT_EQ(shifted.size(), kSteps);
            EXPECT_EQ(two.terms()[1].variable(), VariableId{kSteps});
            EXPECT_EQ(shifted.terms()[kSteps - 1].coefficient(), 3.0);
            EXPECT_EQ(shifted.constant(), static_cast<double>(kSteps));
        }

        TEST(LinExprTest, AnExpressionPrintsEveryDigitOfItsNumbers)
        {
            LinExpr expression;
            expression.add_term(kX.id(), 1.0000001);
            expression.add_term(kY.id(), -123456789.0);
            expression.add_constant(0.1);
            LinExpr negated_zero;
            negated_zero *= -1;

            EXPECT_EQ(absl::StrCat(expression), "1.0000001 variable 0 - 123456789 variable 1 + 0.1");
            EXPECT_EQ(absl::StrCat(negated_zero), "0");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(LinExprDeathTest, AnExpressionThatAppendsAnInfiniteCoefficientEndsTheProgram)
        {
            const auto overflowing = 1e200 * (1e200 * kX + kY);
            LinExpr added;
            LinExpr subtracted;
            LinExpr assigned;

            EXPECT_DEATH(
                static_cast<void>(LinExpr(overflowing)),
                "called `LinExpr::LinExpr` with an expression that appends the coefficient inf for variable 0");
            EXPECT_DEATH(added += overflowing,
                         "called `LinExpr::operator\\+=` with an expression that appends the coefficient inf for "
                         "variable 0");
            EXPECT_DEATH(subtracted -= overflowing,
                         "called `LinExpr::operator-=` with an expression that appends the coefficient -inf for "
                         "variable 0");
            EXPECT_DEATH(assigned = overflowing,
                         "called `LinExpr::operator=` with an expression that appends the coefficient inf for "
                         "variable 0");
        }

        TEST(LinExprDeathTest, AStagedExpressionThatAppendsAnInfiniteCoefficientEndsTheProgram)
        {
            LinExpr expression;
            expression.add_term(kX.id(), 1e200);

            EXPECT_DEATH(expression += 1e200 * expression,
                         "called `LinExpr::operator\\+=` with an expression that appends the coefficient inf for "
                         "variable 0");
            EXPECT_DEATH(expression = expression + 1e200 * expression,
                         "called `LinExpr::operator=` with an expression that appends the coefficient inf for "
                         "variable 0");
        }

        TEST(LinExprDeathTest, AnExpressionThatAppendsAnInfiniteConstantEndsTheProgram)
        {
            const auto overflowing = 1e200 * (kX + 1e200);
            LinExpr added;
            LinExpr subtracted;
            LinExpr assigned;

            EXPECT_DEATH(static_cast<void>(LinExpr(overflowing)),
                         "called `LinExpr::LinExpr` with an expression that takes the constant to inf");
            EXPECT_DEATH(added += overflowing,
                         "called `LinExpr::operator\\+=` with an expression that takes the constant to inf");
            EXPECT_DEATH(subtracted -= overflowing,
                         "called `LinExpr::operator-=` with an expression that takes the constant to -inf");
            EXPECT_DEATH(assigned = overflowing,
                         "called `LinExpr::operator=` with an expression that takes the constant to inf");
        }

        TEST(LinExprDeathTest, AnExpressionThatTakesTheConstantPastTheLargestDoubleEndsTheProgram)
        {
            LinExpr expression;
            expression.add_constant(std::numeric_limits<double>::max());

            EXPECT_DEATH(expression += kX + std::numeric_limits<double>::max(),
                         "called `LinExpr::operator\\+=` with an expression that takes the constant to inf");
        }

        TEST(LinExprDeathTest, ATermOfAnInfiniteCoefficientEndsTheProgram)
        {
            LinExpr expression;

            EXPECT_DEATH(expression.add_term(kX.id(), kInfinity),
                         "called `LinExpr::add_term` with coefficient inf for variable 0");
        }

        TEST(LinExprDeathTest, ATermOfANanCoefficientEndsTheProgram)
        {
            LinExpr expression;

            EXPECT_DEATH(expression.add_term(kY.id(), std::numeric_limits<double>::quiet_NaN()),
                         "called `LinExpr::add_term` with coefficient -?nan for variable 1");
        }

        TEST(LinExprDeathTest, AnInfiniteConstantEndsTheProgram)
        {
            LinExpr expression;

            EXPECT_DEATH(expression.add_constant(-kInfinity), "called `LinExpr::add_constant` with -inf");
        }

        TEST(LinExprDeathTest, AConstantWhoseSumOverflowsEndsTheProgram)
        {
            LinExpr expression;
            expression.add_constant(std::numeric_limits<double>::max());

            EXPECT_DEATH(expression.add_constant(std::numeric_limits<double>::max()),
                         "called `LinExpr::add_constant` with .*, which takes the constant .* to inf");
        }

        TEST(LinExprDeathTest, AnInfiniteNumberAddedEndsTheProgram)
        {
            LinExpr expression;

            EXPECT_DEATH(expression += kInfinity, "called `LinExpr::operator\\+=` with inf");
        }

        TEST(LinExprDeathTest, ANumberWhoseSumWithTheConstantOverflowsEndsTheProgram)
        {
            LinExpr expression;
            expression.add_constant(std::numeric_limits<double>::max());

            EXPECT_DEATH(expression += std::numeric_limits<double>::max(),
                         "called `LinExpr::operator\\+=` with .*, which takes the constant .* to inf");
        }

        TEST(LinExprDeathTest, AnInfiniteNumberSubtractedEndsTheProgram)
        {
            LinExpr expression;

            EXPECT_DEATH(expression -= kInfinity, "called `LinExpr::operator-=` with inf");
        }

        TEST(LinExprDeathTest, ANumberWhoseDifferenceWithTheConstantOverflowsEndsTheProgram)
        {
            LinExpr expression;
            expression.add_constant(-std::numeric_limits<double>::max());

            EXPECT_DEATH(expression -= std::numeric_limits<double>::max(),
                         "called `LinExpr::operator-=` with .*, which takes the constant .* to -inf");
        }

        TEST(LinExprDeathTest, MultiplyingByAnInfiniteFactorEndsTheProgram)
        {
            LinExpr expression = two_x_less_y_plus_five();

            EXPECT_DEATH(expression *= kInfinity, "called `LinExpr::operator\\*=` with factor inf");
        }

        TEST(LinExprDeathTest, MultiplyingACoefficientPastTheLargestDoubleEndsTheProgram)
        {
            LinExpr expression;
            expression.add_term(kX.id(), std::numeric_limits<double>::max());

            EXPECT_DEATH(expression *= 2,
                         "called `LinExpr::operator\\*=` with factor 2, which takes the coefficient "
                         ".* of variable 0 to inf");
        }

        TEST(LinExprDeathTest, MultiplyingTheConstantPastTheLargestDoubleEndsTheProgram)
        {
            LinExpr expression;
            expression.add_constant(std::numeric_limits<double>::max());

            EXPECT_DEATH(expression *= 2,
                         "called `LinExpr::operator\\*=` with factor 2, which takes the constant .* to inf");
        }

        TEST(LinExprDeathTest, DividingByZeroEndsTheProgram)
        {
            LinExpr expression = two_x_less_y_plus_five();

            EXPECT_DEATH(expression /= 0, "called `LinExpr::operator/=` with divisor 0");
        }

        TEST(LinExprDeathTest, DividingByAnInfiniteDivisorEndsTheProgram)
        {
            LinExpr expression = two_x_less_y_plus_five();

            EXPECT_DEATH(expression /= -kInfinity, "called `LinExpr::operator/=` with divisor -inf");
        }

        TEST(LinExprDeathTest, DividingACoefficientPastTheLargestDoubleEndsTheProgram)
        {
            LinExpr expression;
            expression.add_term(kY.id(), std::numeric_limits<double>::max());

            EXPECT_DEATH(expression /= 0.5,
                         "called `LinExpr::operator/=` with divisor 0.5, which takes the coefficient "
                         ".* of variable 1 to inf");
        }

        TEST(LinExprDeathTest, DividingTheConstantPastTheLargestDoubleEndsTheProgram)
        {
            LinExpr expression;
            expression.add_constant(std::numeric_limits<double>::max());

            EXPECT_DEATH(expression /= 0.5,
                         "called `LinExpr::operator/=` with divisor 0.5, which takes the constant .* to inf");
        }

        TEST(LinExprDeathTest, CanonicalizingTermsWhoseSumOverflowsEndsTheProgram)
        {
            LinExpr expression;
            expression.add_term(kX.id(), std::numeric_limits<double>::max());
            expression.add_term(kX.id(), std::numeric_limits<double>::max());

            EXPECT_DEATH(expression.canonicalize(),
                         "called `LinExpr::canonicalize` where the coefficients of variable 0 sum to inf");
        }
#endif

    } // namespace
} // namespace hylix
