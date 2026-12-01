// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/term.h"
#include "hylix/expression/variable.h"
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

        // Whether `sum(range)` is an expression. It is asked through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename R>
        concept Summable = requires(R&& range) { sum(std::forward<R>(range)); };

        // Whether `sum(range, projection)` is an expression.
        template<typename R, typename P>
        concept SummableBy = requires(R&& range, P projection) { sum(std::forward<R>(range), projection); };

        // Gives a variable of each number, as a projection does.
        struct VariableOfNumber
        {
            [[nodiscard]] Variable operator()(const std::size_t number) const
            {
                return Variable(VariableId{number});
            }
        };

        // Gives the number of each variable, which is no expression.
        struct NumberOfVariable
        {
            [[nodiscard]] double operator()(const Variable variable) const
            {
                return static_cast<double>(variable.id().value());
            }
        };

        // A projection that may be called only while it may be changed.
        struct ChangingProjection
        {
            Variable operator()(const Variable variable)
            {
                return variable;
            }
        };

        static_assert(Summable<std::vector<Variable>&>);
        static_assert(Summable<const std::vector<Variable>&>);
        static_assert(Summable<std::vector<Variable>>);
        static_assert(Summable<std::vector<LinExpr>&>);
        static_assert(Summable<std::span<const Term>>);
        static_assert(SummableBy<std::vector<std::size_t>&, VariableOfNumber>);
        // The elements, as projected, must be expressions.
        static_assert(!Summable<std::vector<std::size_t>&>);
        static_assert(!Summable<std::vector<double>>);
        static_assert(!SummableBy<std::vector<Variable>&, NumberOfVariable>);
        static_assert(!SummableBy<std::vector<Variable>&, ChangingProjection>);
        // A range is walked at each appending, so it must allow more than one pass.
        static_assert(!SummableBy<std::ranges::istream_view<std::size_t>&, VariableOfNumber>);
        // A range that is neither viewed nor owned has no place to live.
        static_assert(!Summable<const std::vector<Variable>&&>);
        static_assert(!Summable<Variable>);

        // A sum over a span is a few words, held and passed by value.
        static_assert(std::is_trivially_copyable_v<Summation<std::span<const Variable>, std::identity>>);
        static_assert(sizeof(Summation<std::span<const Variable>, std::identity>) == sizeof(std::span<const Variable>));

        // The view a sum holds: a view of an lvalue, the owner of an rvalue.
        static_assert(std::same_as<decltype(sum(std::declval<std::vector<Variable>&>())),
                                   Summation<std::ranges::ref_view<std::vector<Variable>>, std::identity>>);
        static_assert(std::same_as<decltype(sum(std::declval<std::vector<Variable>>())),
                                   Summation<std::ranges::owning_view<std::vector<Variable>>, std::identity>>);

        // `n` variables, from the id 0.
        std::vector<Variable> variables_up_to(const std::size_t count)
        {
            std::vector<Variable> variables;
            variables.reserve(count);
            for (std::size_t value = 0; value < count; ++value)
            {
                variables.emplace_back(VariableId{value});
            }
            return variables;
        }

        // What a sum of `count` variables from the id 0, each with the coefficient `coefficient`, appends.
        AppendedTerms each_up_to(const std::size_t count, const double coefficient)
        {
            AppendedTerms appended;
            for (std::size_t value = 0; value < count; ++value)
            {
                appended.add_term(VariableId{value}, coefficient);
            }
            return appended;
        }

        TEST(SummationTest, TheSumOfAnEmptyRangeAppendsNothing)
        {
            const std::vector<Variable> none;

            EXPECT_EQ(terms_of(sum(none)), AppendedTerms{});
        }

        TEST(SummationTest, TheSumOfAVectorAppendsEachElementInOrder)
        {
            const std::vector<Variable> variables = variables_up_to(4);

            EXPECT_EQ(terms_of(sum(variables)), each_up_to(4, 1.0));
        }

        TEST(SummationTest, TheSumOfAnRvalueVectorOwnsIt)
        {
            const auto summation = sum(variables_up_to(3));

            EXPECT_EQ(terms_of(summation), each_up_to(3, 1.0));
        }

        TEST(SummationTest, TheSumOfAVectorLvalueViewsIt)
        {
            std::vector<Variable> variables = variables_up_to(2);
            const auto summation = sum(variables);

            variables.emplace_back(VariableId{2});

            EXPECT_EQ(terms_of(summation), each_up_to(3, 1.0));
        }

        TEST(SummationTest, TheScaleReachesEveryElement)
        {
            const std::vector<Variable> variables = variables_up_to(3);

            EXPECT_EQ(terms_of(-3 * sum(variables)), each_up_to(3, -3.0));
        }

        TEST(SummationTest, TheSumOfAFilteredViewAppendsTheElementsThatPass)
        {
            const std::vector<Variable> variables = variables_up_to(6);
            const auto even = [](const Variable variable)
            {
                return variable.id().value() % 2 == 0;
            };
            using Filtered = decltype(variables | std::views::filter(even));
            static_assert(!std::ranges::range<const Filtered>);

            const auto summation = sum(variables | std::views::filter(even));

            const AppendedTerms expected{
                .terms =
                    {
                        AppendedTerm{.variable = VariableId{0}, .coefficient = 1.0},
                        AppendedTerm{.variable = VariableId{2}, .coefficient = 1.0},
                        AppendedTerm{.variable = VariableId{4}, .coefficient = 1.0},
                    },
                .constant = 0.0,
            };
            // A view that cannot be walked while `const` is copied at each appending, so it appends alike each time.
            EXPECT_EQ(terms_of(summation), expected);
            EXPECT_EQ(terms_of(summation), expected);
        }

        // An order of the tests: a volume, and the variables of what is shipped and what is left over.
        struct Order
        {
            double volume;
            Variable shipped;
            Variable slack;

            [[nodiscard]] Term load() const
            {
                return volume * shipped;
            }
        };

        // Three orders over the variables 0 to 5.
        std::vector<Order> orders()
        {
            return {
                Order{.volume = 2.0, .shipped = Variable(VariableId{0}), .slack = Variable(VariableId{3})},
                Order{.volume = 0.5, .shipped = Variable(VariableId{1}), .slack = Variable(VariableId{4})},
                Order{.volume = 4.0, .shipped = Variable(VariableId{2}), .slack = Variable(VariableId{5})},
            };
        }

        TEST(SummationTest, AProjectionGivesTheExpressionOfEachElement)
        {
            const std::vector<Order> three_orders = orders();

            const AppendedTerms expected{
                .terms =
                    {
                        AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0},
                        AppendedTerm{.variable = VariableId{1}, .coefficient = 0.5},
                        AppendedTerm{.variable = VariableId{2}, .coefficient = 4.0},
                    },
                .constant = 0.0,
            };
            EXPECT_EQ(terms_of(sum(three_orders,
                                   [](const Order& order)
            {
                return order.volume * order.shipped;
            })),
                      expected);
            EXPECT_EQ(terms_of(sum(three_orders, &Order::load)), expected);
        }

        TEST(SummationTest, APointerToAMemberIsAProjection)
        {
            const std::vector<Order> three_orders = orders();

            const AppendedTerms expected{
                .terms =
                    {
                        AppendedTerm{.variable = VariableId{3}, .coefficient = 1.0},
                        AppendedTerm{.variable = VariableId{4}, .coefficient = 1.0},
                        AppendedTerm{.variable = VariableId{5}, .coefficient = 1.0},
                    },
                .constant = 0.0,
            };
            EXPECT_EQ(terms_of(sum(three_orders, &Order::slack)), expected);
        }

        TEST(SummationTest, AFilteredAndTransformedViewIsSummedAsWritten)
        {
            const std::vector<Order> three_orders = orders();
            const auto large = [](const Order& order)
            {
                return order.volume >= 1.0;
            };
            const auto load = [](const Order& order)
            {
                return order.volume * order.shipped + 1;
            };

            const LinExpr total(sum(three_orders | std::views::filter(large) | std::views::transform(load)));

            EXPECT_EQ(terms_of(total),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0},
                                  AppendedTerm{.variable = VariableId{2}, .coefficient = 4.0},
                              },
                          .constant = 2.0,
                      }));
        }

        TEST(SummationTest, TheSumOfABorrowedViewOfConstantsIsSummed)
        {
            static constexpr std::array<Variable, 2> kVariables = {Variable(VariableId{7}), Variable(VariableId{8})};

            EXPECT_EQ(terms_of(sum(std::span(kVariables)) + 1),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{7}, .coefficient = 1.0},
                                  AppendedTerm{.variable = VariableId{8}, .coefficient = 1.0},
                              },
                          .constant = 1.0,
                      }));
        }

        TEST(SummationTest, ASumComposesWithTheOperators)
        {
            const std::vector<Variable> variables = variables_up_to(2);
            const std::vector<Literal> literals = {!BinaryVariable(VariableId{5})};

            const LinExpr expression(2 * sum(variables) - sum(literals) + 3);

            EXPECT_EQ(terms_of(expression),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0},
                                  AppendedTerm{.variable = VariableId{1}, .coefficient = 2.0},
                                  AppendedTerm{.variable = VariableId{5}, .coefficient = 1.0},
                              },
                          .constant = 2.0,
                      }));
        }

        TEST(SummationTest, ASumOfVariablesAppendedOnceTheBuffersHaveGrownAllocatesNothing)
        {
            const std::vector<Variable> variables = variables_up_to(16);
            LinExpr expression;
            expression += sum(variables);
            expression.clear();

            const Allocations before = allocations_on_this_thread();
            expression += sum(variables);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(terms_of(expression), each_up_to(16, 1.0));
        }

        TEST(SummationTest, ASumOfExpressionsThatHoldsTheTargetReadsItAsItWasBefore)
        {
            std::vector<LinExpr> expressions(2);
            expressions[0].add_term(VariableId{0}, 1.0);
            expressions[1].add_term(VariableId{1}, 1.0);

            // `e0 += e0 + e1`.
            expressions[0] += sum(expressions);

            EXPECT_EQ(terms_of(expressions[0]),
                      (AppendedTerms{
                          .terms =
                              {
                                  AppendedTerm{.variable = VariableId{0}, .coefficient = 1.0},
                                  AppendedTerm{.variable = VariableId{0}, .coefficient = 1.0},
                                  AppendedTerm{.variable = VariableId{1}, .coefficient = 1.0},
                              },
                          .constant = 0.0,
                      }));
        }

    } // namespace
} // namespace hylix
