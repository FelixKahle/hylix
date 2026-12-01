// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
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

        // Whether `dot(coefficients, expressions)` is an expression. It is asked through a concept, since outside a
        // template a requirement that cannot be met is an error and not an answer.
        template<typename C, typename E>
        concept Dottable = requires(C&& coefficients, E&& expressions) {
            dot(std::forward<C>(coefficients), std::forward<E>(expressions));
        };

        // Keeps every element, so that the view of it is not sized.
        struct Everything
        {
            [[nodiscard]] bool operator()([[maybe_unused]] const double coefficient) const
            {
                return true;
            }
        };

        using FilteredCoefficients = std::ranges::filter_view<std::ranges::ref_view<std::vector<double>>, Everything>;

        static_assert(Dottable<std::vector<double>&, std::vector<Variable>&>);
        static_assert(Dottable<const std::vector<int>&, std::vector<Variable>>);
        static_assert(Dottable<std::array<float, 2>&, std::span<const LinExpr>>);
        // The coefficients are numbers, and the second range holds expressions.
        static_assert(!Dottable<std::vector<Variable>&, std::vector<Variable>&>);
        static_assert(!Dottable<std::array<bool, 3>&, std::vector<Variable>&>);
        static_assert(!Dottable<std::vector<double>&, std::vector<double>&>);
        // Both are sized, so that their sizes can be held equal.
        static_assert(!Dottable<FilteredCoefficients, std::vector<Variable>&>);

        static_assert(std::is_trivially_copyable_v<WeightedSum<std::span<const double>, std::span<const Variable>>>);

        // Three variables from the id 0.
        std::vector<Variable> three_variables()
        {
            return {Variable(VariableId{0}), Variable(VariableId{1}), Variable(VariableId{2})};
        }

        // What `2 x0 - x1 + 0.5 x2` appends, each term scaled by `scale`.
        AppendedTerms weighted(const double scale)
        {
            return AppendedTerms{
                .terms =
                    {
                        AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0 * scale},
                        AppendedTerm{.variable = VariableId{1}, .coefficient = -1.0 * scale},
                        AppendedTerm{.variable = VariableId{2}, .coefficient = 0.5 * scale},
                    },
                .constant = 0.0,
            };
        }

        TEST(WeightedSumTest, ADotProductAppendsEachExpressionTimesItsCoefficient)
        {
            const std::vector<double> cost = {2.0, -1.0, 0.5};
            const std::vector<Variable> variables = three_variables();

            EXPECT_EQ(terms_of(dot(cost, variables)), weighted(1.0));
        }

        TEST(WeightedSumTest, TheScaleReachesEveryTerm)
        {
            const std::vector<double> cost = {2.0, -1.0, 0.5};

            EXPECT_EQ(terms_of(4 * dot(cost, three_variables())), weighted(4.0));
        }

        TEST(WeightedSumTest, TheDotProductOfEmptyRangesAppendsNothing)
        {
            const std::vector<int> none;
            const std::vector<Variable> nothing;

            EXPECT_EQ(terms_of(dot(none, nothing)), AppendedTerms{});
        }

        TEST(WeightedSumTest, CoefficientsOfAnyNumberTypeAndExpressionsOfAnyKindAreTaken)
        {
            const std::array<int, 2> counts = {3, -2};
            const std::vector<LinExpr> expressions(2, LinExpr(Variable(VariableId{4}) + 1));

            EXPECT_EQ(terms_of(dot(counts, expressions)),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{4}, .coefficient = 3.0},
                                  AppendedTerm{.variable = VariableId{4}, .coefficient = -2.0},
                              },
                          .constant = 1.0,
                      }));
        }

        TEST(WeightedSumTest, AViewOfCoefficientsIsWalkedInStepWithTheExpressions)
        {
            const std::vector<double> halves = {4.0, -2.0, 1.0};
            const auto cost = halves |
                std::views::transform([](const double half)
            {
                return half / 2.0;
            });

            EXPECT_EQ(terms_of(dot(cost, three_variables())), weighted(1.0));
        }

        TEST(WeightedSumTest, ADotProductViewsALvalueAndOwnsAnRvalue)
        {
            std::vector<double> cost = {1.0, 1.0, 1.0};
            const auto weighted_sum = dot(cost, three_variables());

            cost = {2.0, -1.0, 0.5};

            EXPECT_EQ(terms_of(weighted_sum), weighted(1.0));
        }

        TEST(WeightedSumTest, ADotProductAppendedOnceTheBuffersHaveGrownAllocatesNothing)
        {
            const std::vector<double> cost = {2.0, -1.0, 0.5};
            const std::vector<Variable> variables = three_variables();
            LinExpr expression;
            expression += dot(cost, variables);
            expression.clear();

            const Allocations before = allocations_on_this_thread();
            expression += dot(cost, variables);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(terms_of(expression), weighted(1.0));
        }

// Where assertions are off a broken precondition is not checked; the walk still ends where the shorter range ends.
#if !HYLIX_ASSERTIONS_ON
        TEST(WeightedSumTest, RangesThatCameToDifferInSizeAreWalkedToTheEndOfTheShorter)
        {
            std::vector<double> cost = {2.0, -1.0, 0.5};
            const std::vector<Variable> variables = three_variables();
            const auto weighted_sum = dot(cost, variables);

            cost.resize(1);

            EXPECT_EQ(terms_of(weighted_sum),
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0}},
                          .constant = 0.0,
                      }));
        }
#endif

#if HYLIX_ASSERTIONS_ON
        TEST(WeightedSumDeathTest, RangesOfDifferentSizesEndTheProgram)
        {
            const std::vector<double> cost = {1.0, 2.0};

            EXPECT_DEATH(static_cast<void>(dot(cost, three_variables())),
                         "called `dot` with 2 coefficients and 3 expressions");
        }

        TEST(WeightedSumDeathTest, RangesThatCameToDifferInSizeEndTheProgramWhenAppended)
        {
            std::vector<double> cost = {2.0, -1.0, 0.5};
            const std::vector<Variable> variables = three_variables();
            const auto weighted_sum = dot(cost, variables);

            cost.push_back(1.0);

            EXPECT_DEATH(static_cast<void>(terms_of(weighted_sum)),
                         "called `WeightedSum::append_to` with 4 coefficients and 3 expressions");
        }

        TEST(WeightedSumDeathTest, AnInfiniteCoefficientEndsTheProgram)
        {
            const std::vector<double> cost = {2.0, kInfinity, 0.5};

            EXPECT_DEATH(static_cast<void>(dot(cost, three_variables())),
                         "called `dot` with a coefficient that is not finite at position 1");
        }

        TEST(WeightedSumDeathTest, ACoefficientThatCameToBeInfiniteEndsTheProgramWhenAppended)
        {
            std::vector<double> cost = {2.0, -1.0, 0.5};
            const auto weighted_sum = dot(cost, three_variables());

            cost[1] = kInfinity;

            EXPECT_DEATH(static_cast<void>(terms_of(weighted_sum)),
                         "called `WeightedSum::append_to` with the coefficient inf at position 1");
        }
#endif

    } // namespace
} // namespace hylix
