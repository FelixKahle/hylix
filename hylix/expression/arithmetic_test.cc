// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/operands.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/weighted_sum.h"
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

        // Whether `left * right` is an expression, each side of the value category its type says. Each is asked
        // through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename L, typename R>
        concept Multiplied = requires { std::declval<L>() * std::declval<R>(); };

        // Whether `left / right` is an expression.
        template<typename L, typename R>
        concept Divided = requires { std::declval<L>() / std::declval<R>(); };

        // Whether `left + right` is an expression.
        template<typename L, typename R>
        concept Added = requires { std::declval<L>() + std::declval<R>(); };

        // Whether `left - right` is an expression.
        template<typename L, typename R>
        concept Subtracted = requires { std::declval<L>() - std::declval<R>(); };

        // Whether `left < right` is an expression.
        template<typename L, typename R>
        concept ComparedByLess = requires(L left, R right) { left < right; };

        // Whether `left > right` is an expression.
        template<typename L, typename R>
        concept ComparedByGreater = requires(L left, R right) { left > right; };

        // Whether `left != right` is an expression.
        template<typename L, typename R>
        concept ComparedByNotEqual = requires(L left, R right) { left != right; };

        // Whether `left == right` is an expression that answers `bool`.
        template<typename L, typename R>
        concept ComparedForABool = requires(L left, R right) {
            { left == right } -> std::same_as<bool>;
        };

        // No product of two expressions: a quadratic expression is not linear.
        static_assert(!Multiplied<Variable, Variable>);
        static_assert(!Multiplied<Term, LinExpr>);
        static_assert(!Multiplied<Addition<Variable, Variable>, Shifted<Variable>>);
        static_assert(!Divided<Variable, Variable>);
        static_assert(!Divided<int, Variable>);
        // No `bool`, no character and no `long double` beside an expression.
        static_assert(!Multiplied<bool, Variable>);
        static_assert(!Multiplied<Variable, bool>);
        static_assert(!Added<char, Variable>);
        static_assert(!Subtracted<Variable, char8_t>);
        // The type is named only to refuse it.
        static_assert(!Multiplied<long double, Variable>); // NOLINT(google-runtime-float)
        static_assert(Multiplied<signed char, Variable> && Multiplied<Variable, float>);
        // Two numbers are no business of the library's operators: they compile as the language's own.
        static_assert(!ExpressionOperand<int> && !ExpressionOperand<double>);
        // A linear program has no strict inequality, and no expression compares for a `bool`.
        static_assert(!ComparedByLess<Variable, Variable>);
        static_assert(!ComparedByGreater<Variable, Term>);
        static_assert(!ComparedByNotEqual<Variable, Variable>);
        static_assert(!ComparedForABool<Variable, Variable>);
        static_assert(!ComparedForABool<Addition<Variable, Variable>, LinExpr>);

        // An expression that cannot be copied, only moved.
        class MoveOnly
        {
        public:
            MoveOnly() = default;
            MoveOnly(const MoveOnly&) = delete;
            MoveOnly& operator=(const MoveOnly&) = delete;
            MoveOnly(MoveOnly&&) = default;
            MoveOnly& operator=(MoveOnly&&) = default;
            ~MoveOnly() = default;

            template<typename Sink>
                requires(TermSink<Sink>)
            void append_to(Sink& sink, const double scale) const
            {
                sink.add_term(VariableId{9}, scale);
            }
        };

        // A move-only expression is moved into a node as an rvalue, and refused at the call as an lvalue, which a
        // node would have to copy.
        static_assert(Added<MoveOnly, Variable> && Multiplied<int, MoveOnly>);
        static_assert(!Added<MoveOnly&, Variable> && !Added<Variable, const MoveOnly&>);
        // A const rvalue cannot be moved from either.
        static_assert(!Added<const MoveOnly, Variable> && !Multiplied<int, const MoveOnly>);
        static_assert(!Multiplied<int, MoveOnly&> && !Subtracted<MoveOnly&, int>);

        static_assert(std::same_as<decltype(2 * std::declval<Variable&>()), Term>);
        static_assert(std::same_as<decltype(std::declval<Term&>() * 2), Term>);
        static_assert(std::same_as<decltype(std::declval<Term&>() / 2), Term>);
        static_assert(std::same_as<decltype(std::declval<Variable&>() + std::declval<Variable&>()),
                                   Addition<Variable, Variable>>);
        static_assert(std::same_as<decltype(std::declval<Scaled<Variable>&>() / 2), Scaled<Variable>>);
        static_assert(std::same_as<decltype(std::declval<Shifted<Term>&>() - 2), Shifted<Term>>);
        static_assert(std::same_as<decltype(std::declval<BinaryVariable&>() + std::declval<Literal&>()),
                                   Addition<BinaryVariable, Literal>>);
        static_assert(std::same_as<decltype(std::declval<Addition<Variable, Variable>&>() * 2),
                                   Scaled<Addition<Variable, Variable>>>);
        static_assert(std::same_as<decltype(-std::declval<LinExpr&>()), Scaled<LinExprView>>);
        static_assert(std::same_as<decltype(+std::declval<LinExpr&>()), LinExprView>);
        static_assert(std::same_as<decltype(+std::declval<LinExpr>()), LinExpr>);
        static_assert(
            std::same_as<decltype(std::declval<Variable&>() + std::declval<LinExpr>()), Addition<Variable, LinExpr>>);
        static_assert(std::same_as<decltype(std::declval<LinExpr>() + 1), Shifted<LinExpr>>);
        // Negation folds as a number times the operand does.
        static_assert(std::same_as<decltype(-std::declval<Variable&>()), Term>);
        static_assert(std::same_as<decltype(-std::declval<BinaryVariable&>()), Term>);
        static_assert(std::same_as<decltype(-std::declval<const Term&>()), Term>);
        static_assert(std::same_as<decltype(-(-std::declval<Variable&>())), Term>);
        static_assert(std::same_as<decltype(-std::declval<Scaled<Literal>>()), Scaled<Literal>>);
        static_assert(std::same_as<decltype(-std::declval<Addition<Variable, Variable>&>()),
                                   Scaled<Addition<Variable, Variable>>>);

        // Each kind is a struct: its name, the type a test keeps it in, how it is made, how it is handed to an
        // operator (an lvalue, or an rvalue, which the operator may take), and, written by hand, what it appends.

        struct VariableKind
        {
            static constexpr std::string_view kName = "variable";
            using Stored = Variable;

            static Stored make()
            {
                return Variable(VariableId{0});
            }

            static Variable& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms = {AppendedTerm{.variable = VariableId{0}, .coefficient = 1.0}},
                    .constant = 0.0,
                };
            }
        };

        struct BinaryKind
        {
            static constexpr std::string_view kName = "binary";
            using Stored = BinaryVariable;

            static Stored make()
            {
                return BinaryVariable(VariableId{1});
            }

            static BinaryVariable&& operand(Stored& stored)
            {
                return std::move(stored);
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms = {AppendedTerm{.variable = VariableId{1}, .coefficient = 1.0}},
                    .constant = 0.0,
                };
            }
        };

        struct LiteralKind
        {
            static constexpr std::string_view kName = "negated_literal";
            using Stored = Literal;

            static Stored make()
            {
                return !BinaryVariable(VariableId{2});
            }

            static const Literal& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms = {AppendedTerm{.variable = VariableId{2}, .coefficient = -1.0}},
                    .constant = 1.0,
                };
            }
        };

        struct TermKind
        {
            static constexpr std::string_view kName = "term";
            using Stored = Term;

            static Stored make()
            {
                return Term(VariableId{3}, 2.5);
            }

            static Term& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms = {AppendedTerm{.variable = VariableId{3}, .coefficient = 2.5}},
                    .constant = 0.0,
                };
            }
        };

        struct ScaledKind
        {
            static constexpr std::string_view kName = "scaled";
            using Stored = Scaled<Addition<Variable, Variable>>;

            static Stored make()
            {
                return Stored(Addition<Variable, Variable>(Variable(VariableId{0}), Variable(VariableId{4})), 3.0);
            }

            static Stored& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms =
                        {
                            AppendedTerm{.variable = VariableId{0}, .coefficient = 3.0},
                            AppendedTerm{.variable = VariableId{4}, .coefficient = 3.0},
                        },
                    .constant = 0.0,
                };
            }
        };

        struct ShiftedKind
        {
            static constexpr std::string_view kName = "shifted";
            using Stored = Shifted<Variable>;

            static Stored make()
            {
                return Stored(Variable(VariableId{5}), 2.0);
            }

            static Stored&& operand(Stored& stored)
            {
                return std::move(stored);
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms = {AppendedTerm{.variable = VariableId{5}, .coefficient = 1.0}},
                    .constant = 2.0,
                };
            }
        };

        struct AdditionKind
        {
            static constexpr std::string_view kName = "addition";
            using Stored = Addition<Variable, Term>;

            static Stored make()
            {
                return Stored(Variable(VariableId{6}), Term(VariableId{0}, -1.0));
            }

            static const Stored& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms =
                        {
                            AppendedTerm{.variable = VariableId{6}, .coefficient = 1.0},
                            AppendedTerm{.variable = VariableId{0}, .coefficient = -1.0},
                        },
                    .constant = 0.0,
                };
            }
        };

        // `2 variable 1 - variable 3 + 4`.
        LinExpr sample_lin_expr()
        {
            LinExpr expression;
            expression.add_term(VariableId{1}, 2.0);
            expression.add_term(VariableId{3}, -1.0);
            expression.add_constant(4.0);
            return expression;
        }

        // What `sample_lin_expr()` appends.
        AppendedTerms sample_lin_expr_terms()
        {
            return AppendedTerms{
                .terms =
                    {
                        AppendedTerm{.variable = VariableId{1}, .coefficient = 2.0},
                        AppendedTerm{.variable = VariableId{3}, .coefficient = -1.0},
                    },
                .constant = 4.0,
            };
        }

        struct LinExprLvalueKind
        {
            static constexpr std::string_view kName = "lin_expr_lvalue";
            using Stored = LinExpr;

            static Stored make()
            {
                return sample_lin_expr();
            }

            static LinExpr& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return sample_lin_expr_terms();
            }
        };

        struct LinExprConstLvalueKind
        {
            static constexpr std::string_view kName = "lin_expr_const_lvalue";
            using Stored = LinExpr;

            static Stored make()
            {
                return sample_lin_expr();
            }

            static const LinExpr& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return sample_lin_expr_terms();
            }
        };

        struct LinExprRvalueKind
        {
            static constexpr std::string_view kName = "lin_expr_rvalue";
            using Stored = LinExpr;

            static Stored make()
            {
                return sample_lin_expr();
            }

            static LinExpr&& operand(Stored& stored)
            {
                return std::move(stored);
            }

            static AppendedTerms expected()
            {
                return sample_lin_expr_terms();
            }
        };

        struct LinExprConstRvalueKind
        {
            static constexpr std::string_view kName = "lin_expr_const_rvalue";
            using Stored = LinExpr;

            static Stored make()
            {
                return sample_lin_expr();
            }

            static const LinExpr&& operand(Stored& stored)
            {
                // The kind is a `const` rvalue: the cast says that, and nothing is moved from.
                return static_cast<const LinExpr&&>(stored);
            }

            static AppendedTerms expected()
            {
                return sample_lin_expr_terms();
            }
        };

        // The variables a sum of the tests adds up, which live as long as the program.
        constexpr std::array<Variable, 2> kSummed = {Variable(VariableId{7}), Variable(VariableId{8})};

        struct SummationKind
        {
            static constexpr std::string_view kName = "summation";
            using Stored = Summation<std::span<const Variable>, std::identity>;

            static Stored make()
            {
                return sum(std::span<const Variable>(kSummed));
            }

            static Stored& operand(Stored& stored)
            {
                return stored;
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms =
                        {
                            AppendedTerm{.variable = VariableId{7}, .coefficient = 1.0},
                            AppendedTerm{.variable = VariableId{8}, .coefficient = 1.0},
                        },
                    .constant = 0.0,
                };
            }
        };

        // The weights and the variables of a weighted sum of the tests, which live as long as the program.
        constexpr std::array<double, 2> kWeights = {2.0, -0.5};
        constexpr std::array<Variable, 2> kWeighted = {Variable(VariableId{9}), Variable(VariableId{10})};

        struct WeightedSumKind
        {
            static constexpr std::string_view kName = "weighted_sum";
            using Stored = WeightedSum<std::span<const double>, std::span<const Variable>>;

            static Stored make()
            {
                return dot(std::span<const double>(kWeights), std::span<const Variable>(kWeighted));
            }

            static Stored&& operand(Stored& stored)
            {
                return std::move(stored);
            }

            static AppendedTerms expected()
            {
                return AppendedTerms{
                    .terms =
                        {
                            AppendedTerm{.variable = VariableId{9}, .coefficient = 2.0},
                            AppendedTerm{.variable = VariableId{10}, .coefficient = -0.5},
                        },
                    .constant = 0.0,
                };
            }
        };

        // A kind of operand, as the typed tests take one.
        template<typename Kind>
        concept OperandKind = requires(typename Kind::Stored& stored) {
            { Kind::kName } -> std::convertible_to<std::string_view>;
            { Kind::make() } -> std::same_as<typename Kind::Stored>;
            { Kind::operand(stored) } -> ExpressionOperand;
            { Kind::expected() } -> std::same_as<AppendedTerms>;
        };

        // What `left + right` appends: the terms of `left`, then those of `right`, and the sum of the constants.
        AppendedTerms concatenated(const AppendedTerms& left, const AppendedTerms& right)
        {
            AppendedTerms result = left;
            result.terms.insert(result.terms.end(), right.terms.begin(), right.terms.end());
            result.constant += right.constant;
            return result;
        }

        // What `factor * operand` appends: every coefficient and the constant times `factor`.
        AppendedTerms scaled_by(const AppendedTerms& operand, const double factor)
        {
            AppendedTerms result = operand;
            for (AppendedTerm& term : result.terms)
            {
                term.coefficient *= factor;
            }
            result.constant *= factor;
            return result;
        }

        // What `operand + constant` appends.
        AppendedTerms shifted_by(const AppendedTerms& operand, const double constant)
        {
            AppendedTerms result = operand;
            result.constant += constant;
            return result;
        }

        // Names each instance of a typed test over one kind.
        class KindNames
        {
        public:
            template<typename Kind>
                requires(OperandKind<Kind>)
            [[nodiscard]] static std::string GetName([[maybe_unused]] const int position)
            {
                return std::string(Kind::kName);
            }
        };

        // The operators that take one expression, and those that take an expression and a number.
        template<typename Kind>
            requires(OperandKind<Kind>)
        class ArithmeticWithANumberTest : public ::testing::Test
        {
        };

        using Kinds = ::testing::Types<VariableKind, BinaryKind, LiteralKind, TermKind, ScaledKind, ShiftedKind,
                                       AdditionKind, LinExprLvalueKind, LinExprConstLvalueKind, LinExprRvalueKind,
                                       LinExprConstRvalueKind, SummationKind, WeightedSumKind>;
        TYPED_TEST_SUITE(ArithmeticWithANumberTest, Kinds, KindNames);

        TYPED_TEST(ArithmeticWithANumberTest, PlusGivesTheExpression)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(+TypeParam::operand(stored)), TypeParam::expected());
        }

        TYPED_TEST(ArithmeticWithANumberTest, MinusScalesByMinusOne)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(-TypeParam::operand(stored)), scaled_by(TypeParam::expected(), -1.0));
        }

        TYPED_TEST(ArithmeticWithANumberTest, ANumberAddedOnTheRightShifts)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(TypeParam::operand(stored) + 3), shifted_by(TypeParam::expected(), 3.0));
        }

        TYPED_TEST(ArithmeticWithANumberTest, ANumberAddedOnTheLeftShifts)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(0.5F + TypeParam::operand(stored)), shifted_by(TypeParam::expected(), 0.5));
        }

        TYPED_TEST(ArithmeticWithANumberTest, ANumberSubtractedShiftsDown)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(TypeParam::operand(stored) - 1.5), shifted_by(TypeParam::expected(), -1.5));
        }

        TYPED_TEST(ArithmeticWithANumberTest, AnExpressionSubtractedFromANumberIsNegatedAndShifted)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(7 - TypeParam::operand(stored)),
                      shifted_by(scaled_by(TypeParam::expected(), -1.0), 7.0));
        }

        TYPED_TEST(ArithmeticWithANumberTest, ANumberOnTheLeftScales)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(-2 * TypeParam::operand(stored)), scaled_by(TypeParam::expected(), -2.0));
        }

        TYPED_TEST(ArithmeticWithANumberTest, ANumberOnTheRightScales)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(TypeParam::operand(stored) * 4U), scaled_by(TypeParam::expected(), 4.0));
        }

        TYPED_TEST(ArithmeticWithANumberTest, ANumberDividesAsItsReciprocalScales)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            EXPECT_EQ(terms_of(TypeParam::operand(stored) / 4), scaled_by(TypeParam::expected(), 0.25));
        }

        TYPED_TEST(ArithmeticWithANumberTest, OperatorsCompose)
        {
            typename TypeParam::Stored stored = TypeParam::make();

            // `2 * (e + 1) / 4 - 3`, whatever folding each step does.
            EXPECT_EQ(terms_of(2 * (TypeParam::operand(stored) + 1) / 4 - 3),
                      shifted_by(scaled_by(shifted_by(TypeParam::expected(), 1.0), 0.5), -3.0));
        }

        // A pair of kinds: the left operand and the right.
        template<typename LeftKind, typename RightKind>
            requires(OperandKind<LeftKind> && OperandKind<RightKind>)
        struct KindPair
        {
            using Left = LeftKind;
            using Right = RightKind;
        };

        // A pair of kinds, as the typed test takes one.
        template<typename Pair>
        concept OperandKindPair = OperandKind<typename Pair::Left> && OperandKind<typename Pair::Right>;

        // Names each instance of the typed test over pairs by its two kinds.
        class KindPairNames
        {
        public:
            template<typename Pair>
                requires(OperandKindPair<Pair>)
            [[nodiscard]] static std::string GetName([[maybe_unused]] const int position)
            {
                return std::string(Pair::Left::kName) + "_and_" + std::string(Pair::Right::kName);
            }
        };

        // Every pair of the kinds of `KindList`, as a `::testing::Types`: the left kind runs slowest.
        template<typename... Kinds>
            requires((OperandKind<Kinds> && ...))
        struct EveryPairOf
        {
            template<typename LeftKind>
                requires(OperandKind<LeftKind>)
            using WithLeft = std::tuple<KindPair<LeftKind, Kinds>...>;

            using Tuple = decltype(std::tuple_cat(std::declval<WithLeft<Kinds>>()...));
        };

        // The `::testing::Types` of the elements of a tuple.
        template<typename Tuple>
            requires(std::tuple_size_v<Tuple> > 0)
        struct TypesOfTuple;

        template<typename... Elements>
            requires(sizeof...(Elements) > 0)
        struct TypesOfTuple<std::tuple<Elements...>>
        {
            using Type = ::testing::Types<Elements...>;
        };

        using KindPairs =
            TypesOfTuple<EveryPairOf<VariableKind, BinaryKind, LiteralKind, TermKind, ScaledKind, ShiftedKind,
                                     AdditionKind, LinExprLvalueKind, LinExprConstLvalueKind, LinExprRvalueKind,
                                     LinExprConstRvalueKind, SummationKind, WeightedSumKind>::Tuple>::Type;

        // The operators that take two expressions.
        template<typename Pair>
            requires(OperandKindPair<Pair>)
        class ArithmeticOfTwoExpressionsTest : public ::testing::Test
        {
        };

        TYPED_TEST_SUITE(ArithmeticOfTwoExpressionsTest, KindPairs, KindPairNames);

        TYPED_TEST(ArithmeticOfTwoExpressionsTest, ASumAppendsTheLeftAndThenTheRight)
        {
            using Left = typename TypeParam::Left;
            using Right = typename TypeParam::Right;
            typename Left::Stored left = Left::make();
            typename Right::Stored right = Right::make();

            EXPECT_EQ(terms_of(Left::operand(left) + Right::operand(right)),
                      concatenated(Left::expected(), Right::expected()));
        }

        TYPED_TEST(ArithmeticOfTwoExpressionsTest, ADifferenceAppendsTheLeftAndThenTheNegatedRight)
        {
            using Left = typename TypeParam::Left;
            using Right = typename TypeParam::Right;
            typename Left::Stored left = Left::make();
            typename Right::Stored right = Right::make();

            EXPECT_EQ(terms_of(Left::operand(left) - Right::operand(right)),
                      concatenated(Left::expected(), scaled_by(Right::expected(), -1.0)));
        }

        constexpr Variable kX(VariableId{0});
        constexpr Variable kY(VariableId{1});
        constexpr Variable kZ(VariableId{2});

        TEST(ArithmeticTest, ANumberTimesATermMultipliesItsCoefficient)
        {
            const Term term = 3 * (2 * kX);

            EXPECT_EQ(term.variable(), kX.id());
            EXPECT_EQ(term.coefficient(), 6.0);
            EXPECT_EQ((term / 4).coefficient(), 1.5);
            EXPECT_EQ((kY / 8).coefficient(), 0.125);
        }

        TEST(ArithmeticTest, NegationFoldsIntoATermOrAFactor)
        {
            const Term negated = -kX;
            const Term twice = -(-kX);
            const Scaled<Addition<Variable, Variable>> scaled = -(3 * (kX + kY));

            EXPECT_EQ(negated.coefficient(), -1.0);
            EXPECT_EQ(twice.coefficient(), 1.0);
            EXPECT_EQ((-Term(kY.id(), 2.5)).coefficient(), -2.5);
            EXPECT_EQ(scaled.factor(), -3.0);
        }

        TEST(ArithmeticTest, AMoveOnlyExpressionIsMovedIntoTheNode)
        {
            EXPECT_EQ(terms_of(MoveOnly{} + kX), concatenated(terms_of(Variable(VariableId{9})), terms_of(kX)));
        }

        TEST(ArithmeticTest, ANumberTimesAScaledNodeMultipliesItsFactor)
        {
            const Scaled<Addition<Variable, Variable>> scaled = 2 * (3 * (kX + kY));

            EXPECT_EQ(scaled.factor(), 6.0);
            EXPECT_EQ((scaled / 4).factor(), 1.5);
        }

        TEST(ArithmeticTest, ANumberAddedToAShiftedNodeMovesItsConstant)
        {
            const Shifted<Variable> shifted = 1 + (kX + 2) - 4;

            EXPECT_EQ(shifted.constant(), -1.0);
            EXPECT_EQ(shifted.operand().id(), kX.id());
        }

        TEST(ArithmeticTest, ALinExprRvalueOnTheLeftIsReusedAndKeepsItsBuffer)
        {
            LinExpr expression = sample_lin_expr();
            expression.reserve(8);
            const Term* const buffer = expression.terms().data();

            const LinExpr result = (std::move(expression) + kZ - 2 * kX) * 2;

            EXPECT_EQ(result.terms().data(), buffer);
            EXPECT_EQ(
                terms_of(result),
                scaled_by(concatenated(concatenated(sample_lin_expr_terms(), terms_of(kZ)), terms_of(-2 * kX)), 2.0));
        }

        TEST(ArithmeticTest, ANodeMadeFromATemporaryLinExprOwnsIt)
        {
            const auto node = 2 * sample_lin_expr() + kX;

            static_assert(std::same_as<std::remove_cvref_t<decltype(node)>, Addition<Scaled<LinExpr>, Variable>>);
            EXPECT_EQ(terms_of(node), concatenated(scaled_by(sample_lin_expr_terms(), 2.0), terms_of(kX)));
        }

        TEST(ArithmeticTest, ANodeMadeFromALinExprLvalueViewsIt)
        {
            LinExpr expression = sample_lin_expr();
            const auto node = 2 * expression + kX;
            static_assert(std::same_as<std::remove_cvref_t<decltype(node)>, Addition<Scaled<LinExprView>, Variable>>);

            expression.add_term(kZ.id(), 1.0);

            EXPECT_EQ(terms_of(node), concatenated(scaled_by(terms_of(expression), 2.0), terms_of(kX)));
        }

        TEST(ArithmeticTest, ANodeOfLeavesIsAValueThatOutlivesItsOperands)
        {
            Addition<Variable, Term> node(kX, Term(kX.id(), 1.0));
            {
                const Variable first(VariableId{5});
                const Variable second(VariableId{6});
                node = first + 2 * second;
            }

            EXPECT_EQ(terms_of(node),
                      concatenated(terms_of(Variable(VariableId{5})), terms_of(2 * Variable(VariableId{6}))));
        }

        TEST(ArithmeticTest, AnExpressionPlusTwiceItselfLessItselfDoubles)
        {
            LinExpr expression = sample_lin_expr();

            expression += 2 * expression - expression;

            expression.canonicalize();
            EXPECT_EQ(terms_of(expression), scaled_by(sample_lin_expr_terms(), 2.0));
        }

        TEST(ArithmeticTest, AnExpressionAddedToItselfThroughAnOperatorDoubles)
        {
            LinExpr expression = sample_lin_expr();

            expression += +expression;

            EXPECT_EQ(terms_of(expression), concatenated(sample_lin_expr_terms(), sample_lin_expr_terms()));
        }

        TEST(ArithmeticTest, AssigningTheExpressionPlusAVariableInALoopAppendsEachVariable)
        {
            LinExpr total;
            constexpr std::size_t kSteps = 1'000;

            for (std::size_t step = 0; step < kSteps; ++step)
            {
                total = total + Variable(VariableId{step});
            }

            ASSERT_EQ(total.size(), kSteps);
            for (std::size_t step = 0; step < kSteps; ++step)
            {
                EXPECT_EQ(total.terms()[step].variable(), VariableId{step});
            }
            EXPECT_EQ(total.constant(), 0.0);
        }

        TEST(ArithmeticTest, AssigningAVariablePlusTheExpressionPutsTheVariableFirst)
        {
            LinExpr expression = sample_lin_expr();

            expression = kX + expression;

            EXPECT_EQ(terms_of(expression), concatenated(terms_of(kX), sample_lin_expr_terms()));
        }

#if HYLIX_ASSERTIONS_ON
        TEST(ArithmeticDeathTest, AnInfiniteFactorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(kInfinity * kX), "called `operator\\*` with factor inf");
            EXPECT_DEATH(static_cast<void>(kX * -kInfinity), "called `operator\\*` with factor -inf");
            EXPECT_DEATH(static_cast<void>(kInfinity * (kX + kY)), "called `operator\\*` with factor inf");
            EXPECT_DEATH(static_cast<void>(kInfinity * Term(kX.id(), 1.0)), "called `operator\\*` with factor inf");
            EXPECT_DEATH(static_cast<void>(kInfinity * -kX), "called `operator\\*` with factor inf");
            EXPECT_DEATH(static_cast<void>(sample_lin_expr() * kInfinity),
                         "called `LinExpr::operator\\*=` with factor inf");
        }

        TEST(ArithmeticDeathTest, ANanFactorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(std::numeric_limits<double>::quiet_NaN() * kX),
                         "called `operator\\*` with factor -?nan");
        }

        TEST(ArithmeticDeathTest, AFoldedProductPastTheLargestDoubleEndsTheProgram)
        {
            constexpr double kLargest = std::numeric_limits<double>::max();

            EXPECT_DEATH(static_cast<void>(2 * Term(kX.id(), kLargest)),
                         "called `operator\\*` with factor 2, which takes the coefficient .* to inf");
            EXPECT_DEATH(static_cast<void>(2 * (kLargest * (kX + kY))),
                         "called `operator\\*` with factor 2, which takes the factor .* to inf");
        }

        TEST(ArithmeticDeathTest, AnInfiniteConstantEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(kX + kInfinity), "called `operator\\+` with constant inf");
            EXPECT_DEATH(static_cast<void>(kInfinity + kX), "called `operator\\+` with constant inf");
            EXPECT_DEATH(static_cast<void>((kX + 1) + kInfinity), "called `operator\\+` with constant inf");
            EXPECT_DEATH(static_cast<void>(kX - kInfinity), "called `operator-` with constant inf");
            EXPECT_DEATH(static_cast<void>((kX + 1) - kInfinity), "called `operator-` with constant inf");
            EXPECT_DEATH(static_cast<void>(kInfinity - kX), "called `operator-` with constant inf");
        }

        TEST(ArithmeticDeathTest, AFoldedConstantPastTheLargestDoubleEndsTheProgram)
        {
            constexpr double kLargest = std::numeric_limits<double>::max();

            EXPECT_DEATH(static_cast<void>((kX + kLargest) + kLargest),
                         "called `operator\\+` with constant .*, which takes the constant .* to inf");
            EXPECT_DEATH(static_cast<void>((kX - kLargest) - kLargest),
                         "called `operator-` with constant .*, which takes the constant .* to -inf");
        }

        TEST(ArithmeticDeathTest, ADivisorOfZeroEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(kX / 0), "called `operator/` with divisor 0");
            EXPECT_DEATH(static_cast<void>(Term(kX.id(), 1.0) / 0.0), "called `operator/` with divisor 0");
            EXPECT_DEATH(static_cast<void>(-kX / 0), "called `operator/` with divisor 0");
            EXPECT_DEATH(static_cast<void>((kX + kY) / 0), "called `operator/` with divisor 0");
        }

        TEST(ArithmeticDeathTest, AnInfiniteDivisorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(kX / kInfinity), "called `operator/` with divisor inf");
            EXPECT_DEATH(static_cast<void>(Term(kX.id(), 1.0) / kInfinity), "called `operator/` with divisor inf");
            EXPECT_DEATH(static_cast<void>(-kX / -kInfinity), "called `operator/` with divisor -inf");
            EXPECT_DEATH(static_cast<void>((kX + kY) / kInfinity), "called `operator/` with divisor inf");
        }

        TEST(ArithmeticDeathTest, ADivisorWhoseQuotientIsNotFiniteEndsTheProgram)
        {
            constexpr double kTiny = std::numeric_limits<double>::denorm_min();

            EXPECT_DEATH(static_cast<void>(kX / kTiny), "called `operator/` with divisor .*, whose reciprocal inf");
            EXPECT_DEATH(static_cast<void>((kX + kY) / kTiny),
                         "called `operator/` with divisor .*, whose reciprocal inf");
            EXPECT_DEATH(static_cast<void>(Term(kX.id(), 2.0) / kTiny),
                         "called `operator/` with divisor .*, which takes the coefficient 2 to inf");
            EXPECT_DEATH(static_cast<void>((2 * -(kX + kY)) / kTiny),
                         "called `operator/` with divisor .*, which takes the factor -2 to -inf");
        }
#endif

    } // namespace
} // namespace hylix
