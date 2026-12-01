// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <format>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/expression_text.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    // A type that names an expression as a constraint does and is no constraint. It stands outside the anonymous
    // namespace, where a type that is declared and never made is no warning; only the concept asks of it.
    struct ImpostorConstraint
    {
        using Expression = Variable;
    };

    // An expression that cannot be copied, only moved. Its members are declared and not defined: only the concepts
    // and the traits ask for them.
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

        // A constraint of any expression is one, and nothing else is: not a reference to one, not an expression, and
        // not a type that only names an expression.
        static_assert(Constraint<LinearConstraint<Variable>>);
        static_assert(Constraint<LinearConstraint<LinExpr>>);
        static_assert(Constraint<LinearConstraint<LinExprView>>);
        static_assert(Constraint<LinearConstraint<Addition<Variable, Scaled<Term>>>>);
        // In every chain state.
        static_assert(Constraint<LinearConstraint<Variable, Chain::kOpenAbove>>);
        static_assert(Constraint<LinearConstraint<LinExpr, Chain::kOpenBelow>>);
        static_assert(!Constraint<const LinearConstraint<Variable, Chain::kOpenAbove>&>);
        static_assert(std::same_as<LinearConstraint<Variable>, LinearConstraint<Variable, Chain::kClosed>>);
        static_assert(LinearConstraint<Term, Chain::kOpenBelow>::kChainState == Chain::kOpenBelow);
        static_assert(!Constraint<const LinearConstraint<Variable>&>);
        static_assert(!Constraint<LinearConstraint<Variable>&&>);
        static_assert(!Constraint<Variable>);
        static_assert(!Constraint<LinExpr>);
        static_assert(!Constraint<Bounds>);
        static_assert(!Constraint<ImpostorConstraint>);
        static_assert(!Constraint<int>);

        // A constraint is no expression, so no operator of the expressions takes one.
        static_assert(!LinearExpression<LinearConstraint<Variable>>);

        // Whether `left == right` is an expression.
        template<typename L, typename R>
        concept ComparedForEquality = requires(const L& left, const R& right) { left == right; };

        // A constraint is compared with nothing.
        static_assert(!ComparedForEquality<LinearConstraint<Variable>, LinearConstraint<Variable>>);
        static_assert(!ComparedForEquality<LinearConstraint<Variable, Chain::kOpenAbove>,
                                           LinearConstraint<Variable, Chain::kOpenAbove>>);
        static_assert(!std::equality_comparable<LinearConstraint<Term>>);

        // A constraint is copyable where its expression is, a few words where the expression is, and holds no pointer
        // of its own.
        static_assert(std::is_trivially_copyable_v<LinearConstraint<Addition<Variable, Term>>>);
        static_assert(std::copyable<LinearConstraint<LinExpr>>);
        static_assert(std::movable<LinearConstraint<MoveOnlyExpression>>);
        static_assert(!std::copy_constructible<LinearConstraint<MoveOnlyExpression>>);
        static_assert(sizeof(LinearConstraint<Variable>) == sizeof(Variable) + sizeof(Bounds));

        static_assert(std::formattable<LinearConstraint<Variable>, char>);
        static_assert(std::formattable<LinearConstraint<LinExpr>, char>);

        TEST(LinearConstraintTest, AConstraintHoldsItsExpressionAndItsBounds)
        {
            const LinearConstraint<Shifted<Term>> constraint(2 * kX + 3, Bounds::at_most(10));

            EXPECT_EQ(terms_of(constraint.expression()),
                      (AppendedTerms{
                          .terms = {AppendedTerm{
                              .variable = kX.id(),
                              .coefficient = 2.0,
                          }},
                          .constant = 3.0,
                      }));
            EXPECT_EQ(constraint.bounds(), Bounds::at_most(10));
        }

        TEST(LinearConstraintTest, TheExpressionKeepsItsConstant)
        {
            const LinearConstraint<Shifted<Variable>> constraint(kX - 4, Bounds::equal(0));

            EXPECT_EQ(terms_of(constraint.expression()).constant, -4.0);
            EXPECT_EQ(constraint.bounds(), Bounds::equal(0));
        }

        TEST(LinearConstraintTest, TheExpressionOfAConstraintAboutToEndIsMovedOut)
        {
            LinExpr expression(kX + kY);
            LinearConstraint<LinExpr> constraint(std::move(expression), Bounds::at_least(1));

            const LinExpr taken(std::move(constraint).expression());

            EXPECT_EQ(terms_of(taken), terms_of(kX + kY));
            // The constraint is left with the moved-from expression, which is empty.
            EXPECT_TRUE(constraint.expression().empty()); // NOLINT(bugprone-use-after-move): read on purpose.
        }

        TEST(LinearConstraintTest, ACopyHoldsTheSameExpressionAndBoundsOfItsOwn)
        {
            LinearConstraint<LinExpr> original(LinExpr(2 * kX - kY), Bounds::between(0, 5));

            const LinearConstraint<LinExpr> copy = original;
            original = LinearConstraint<LinExpr>(LinExpr(kZ), Bounds::free());

            EXPECT_EQ(terms_of(copy.expression()), terms_of(2 * kX - kY));
            EXPECT_EQ(copy.bounds(), Bounds::between(0, 5));
            EXPECT_EQ(terms_of(original.expression()), terms_of(kZ));
        }

        // A constraint, made anew at each call, and the text it prints as, for one case of the typed test.
        struct AtMostText
        {
            static LinearConstraint<Shifted<Term>> make()
            {
                return LinearConstraint<Shifted<Term>>(2 * kX + 3, Bounds::at_most(10));
            }
            static constexpr std::string_view kText = "2 variable 0 + 3 <= 10";
            static constexpr std::string_view kName = "at_most";
        };

        struct AtLeastText
        {
            static LinearConstraint<Variable> make()
            {
                return LinearConstraint<Variable>(kX, Bounds::at_least(2));
            }
            static constexpr std::string_view kText = "variable 0 >= 2";
            static constexpr std::string_view kName = "at_least";
        };

        struct EqualText
        {
            static LinearConstraint<Variable> make()
            {
                return LinearConstraint<Variable>(kX, Bounds::equal(4));
            }
            static constexpr std::string_view kText = "variable 0 == 4";
            static constexpr std::string_view kName = "equal";
        };

        struct RangeText
        {
            static LinearConstraint<Addition<Variable, Variable>> make()
            {
                return LinearConstraint<Addition<Variable, Variable>>(kX + kY, Bounds::between(0, 10));
            }
            static constexpr std::string_view kText = "0 <= variable 0 + variable 1 <= 10";
            static constexpr std::string_view kName = "range";
        };

        struct FreeText
        {
            static LinearConstraint<Variable> make()
            {
                return LinearConstraint<Variable>(kX, Bounds::free());
            }
            static constexpr std::string_view kText = "variable 0 free";
            static constexpr std::string_view kName = "free";
        };

        struct EmptyText
        {
            static LinearConstraint<Addition<Variable, Scaled<Variable>>> make()
            {
                return LinearConstraint<Addition<Variable, Scaled<Variable>>>(kX - kY, Bounds::between(5, 2));
            }
            static constexpr std::string_view kText = "5 <= variable 0 - variable 1 <= 2";
            static constexpr std::string_view kName = "empty";
        };

        struct OwnedText
        {
            static LinearConstraint<LinExpr> make()
            {
                return LinearConstraint<LinExpr>(LinExpr(0.5 * kY - 1), Bounds::at_least(-2.25));
            }
            static constexpr std::string_view kText = "0.5 variable 1 - 1 >= -2.25";
            static constexpr std::string_view kName = "owned";
        };

        struct NothingText
        {
            static LinearConstraint<LinExpr> make()
            {
                return LinearConstraint<LinExpr>(LinExpr(), Bounds::at_least(1));
            }
            static constexpr std::string_view kText = "0 >= 1";
            static constexpr std::string_view kName = "nothing";
        };

        // A case of the typed test of the text of a constraint.
        template<typename Case>
        concept TextCase = requires {
            { Case::make() } -> Constraint;
            { Case::kText } -> std::convertible_to<std::string_view>;
            { Case::kName } -> std::convertible_to<std::string_view>;
        };

        // Names each instance of the typed test by its case.
        class TextCaseNames
        {
        public:
            template<typename Case>
                requires(TextCase<Case>)
            [[nodiscard]] static std::string GetName([[maybe_unused]] const int position)
            {
                return std::string(Case::kName);
            }
        };

        // The text of every form of constraint, through each of the three ways it prints.
        template<typename Case>
            requires(TextCase<Case>)
        class LinearConstraintTextTest : public ::testing::Test
        {
        };

        using TextCases = ::testing::Types<AtMostText, AtLeastText, EqualText, RangeText, FreeText, EmptyText,
                                           OwnedText, NothingText>;
        TYPED_TEST_SUITE(LinearConstraintTextTest, TextCases, TextCaseNames);

        TYPED_TEST(LinearConstraintTextTest, StrCatPrintsTheText)
        {
            EXPECT_EQ(absl::StrCat(TypeParam::make()), TypeParam::kText);
        }

        TYPED_TEST(LinearConstraintTextTest, StdFormatPrintsTheText)
        {
            EXPECT_EQ(std::format("{}", TypeParam::make()), TypeParam::kText);
        }

        TYPED_TEST(LinearConstraintTextTest, AStreamPrintsTheText)
        {
            std::ostringstream stream;

            stream << TypeParam::make();

            EXPECT_EQ(stream.str(), TypeParam::kText);
        }

        // The name `x` for the variable 0, and none for any other.
        struct NameOfTheFirst
        {
            [[nodiscard]] std::optional<std::string_view> operator()(const VariableId variable) const
            {
                return variable.value() == 0 ? std::optional<std::string_view>("x") : std::nullopt;
            }
        };

        TEST(LinearConstraintTest, AConstraintIsWrittenWithTheNamesAReaderGivesInEachFormOfItsBounds)
        {
            const Variable x{VariableId{0}};
            const Variable y{VariableId{1}};
            const auto text = [](const Bounds bounds)
            {
                std::string written;
                TextSink sink(written);
                write_constraint(sink, LinExpr(Variable(VariableId{0}) + 3), bounds, NameOfTheFirst{});
                return written;
            };

            EXPECT_EQ(text(Bounds::at_most(10.0)), "x + 3 <= 10");
            EXPECT_EQ(text(Bounds::at_least(0.0)), "x + 3 >= 0");
            EXPECT_EQ(text(Bounds::between(1.0, 4.0)), "1 <= x + 3 <= 4");
            EXPECT_EQ(text(Bounds::equal(2.0)), "x + 3 == 2");
            EXPECT_EQ(text(Bounds::free()), "x + 3 free");
            const LinExpr expression(2 * y - x);
            std::string unnamed;
            TextSink sink(unnamed);
            write_constraint(sink, expression, Bounds::at_most(1.0), NoNames{});
            EXPECT_EQ(unnamed, absl::StrCat(LinearConstraint<LinExpr>(expression, Bounds::at_most(1.0))));
            EXPECT_EQ(unnamed, "2 variable 1 - variable 0 <= 1");
        }

        TEST(LinearConstraintTest, AnOpenConstraintPrintsAsAClosedOneOfItsBounds)
        {
            const LinearConstraint<Variable, Chain::kOpenAbove> open_above(kX, Bounds::at_least(2));
            const LinearConstraint<Variable, Chain::kOpenBelow> open_below(kX, Bounds::at_most(2));
            std::ostringstream stream;
            stream << open_below;

            EXPECT_EQ(absl::StrCat(open_above), "variable 0 >= 2");
            EXPECT_EQ(std::format("{}", open_above), "variable 0 >= 2");
            EXPECT_EQ(stream.str(), "variable 0 <= 2");
        }

        TEST(LinearConstraintTest, AChainStatePrintsAsItsWordsThroughEachWay)
        {
            std::ostringstream stream;
            stream << Chain::kOpenBelow;

            EXPECT_EQ(absl::StrCat(Chain::kClosed), "closed");
            EXPECT_EQ(absl::StrCat(Chain::kOpenAbove), "open above");
            EXPECT_EQ(std::format("{}", Chain::kOpenAbove), "open above");
            EXPECT_EQ(std::format("{:>8}", Chain::kClosed), "  closed");
            EXPECT_EQ(stream.str(), "open below");
        }

        TEST(LinearConstraintTest, StdFormatTakesTheSpecificationOfAString)
        {
            EXPECT_EQ(std::format("{:>17}", LinearConstraint<Variable>(kX, Bounds::at_least(2))), "  variable 0 >= 2");
        }

    } // namespace
} // namespace hylix
