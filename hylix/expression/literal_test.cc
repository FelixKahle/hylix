// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    namespace
    {

        using ::hylix::testing::AppendedTerm;
        using ::hylix::testing::AppendedTerms;
        using ::hylix::testing::terms_of;

        static_assert(LinearExpression<BinaryVariable>);
        static_assert(LinearExpression<Literal>);
        static_assert(std::is_trivially_copyable_v<BinaryVariable> && sizeof(BinaryVariable) == sizeof(std::size_t));
        static_assert(std::is_trivially_copyable_v<Literal>);
        static_assert(std::is_default_constructible_v<BinaryVariable> && std::is_default_constructible_v<Literal>);
        static_assert(std::formattable<BinaryVariable, char> && std::formattable<Literal, char>);

        // A binary variable is a variable and a literal, and neither is a binary variable without being said to be.
        static_assert(std::is_convertible_v<BinaryVariable, Variable>);
        static_assert(std::is_convertible_v<BinaryVariable, Literal>);
        static_assert(!std::is_convertible_v<Variable, BinaryVariable>);
        static_assert(!std::is_convertible_v<Variable, Literal>);
        static_assert(!std::is_convertible_v<Literal, BinaryVariable>);
        static_assert(!std::is_convertible_v<VariableId, BinaryVariable>);
        static_assert(std::is_constructible_v<BinaryVariable, VariableId>);

        static_assert(LiteralLike<BinaryVariable>);
        static_assert(LiteralLike<Literal>);
        static_assert(!LiteralLike<Variable>);
        static_assert(!LiteralLike<VariableId>);
        static_assert(!LiteralLike<double>);

        // Whether `!operand` is an expression. It is asked through a concept, since outside a template a requirement
        // that cannot be met is an error and not an answer.
        template<typename T>
        concept Negatable = requires(const T& operand) {
            { !operand } -> std::same_as<Literal>;
        };

        // Negation is for what is binary alone: a continuous variable has none.
        static_assert(Negatable<BinaryVariable>);
        static_assert(Negatable<Literal>);
        static_assert(!Negatable<Variable>);

        // Whether `left == right` is an expression that answers `bool`.
        template<typename L, typename R>
        concept ComparedForABool = requires(const L& left, const R& right) {
            { left == right } -> std::same_as<bool>;
        };

        static_assert(!ComparedForABool<BinaryVariable, BinaryVariable>);
        static_assert(!ComparedForABool<Literal, Literal>);

        TEST(LiteralTest, ABinaryVariableGivesBackItsIdAndIsThatVariable)
        {
            const BinaryVariable binary(VariableId{5});
            const Variable variable = binary;

            EXPECT_EQ(binary.id(), VariableId{5});
            EXPECT_EQ(variable.id(), VariableId{5});
            EXPECT_EQ(BinaryVariable{}.id(), VariableId{});
        }

        TEST(LiteralTest, ABinaryVariableIsAPlainLiteralAndItsNegationANegatedOne)
        {
            const BinaryVariable binary(VariableId{5});
            const Literal plain = binary;
            const Literal negated = !binary;

            EXPECT_EQ(plain.variable(), VariableId{5});
            EXPECT_FALSE(plain.is_negated());
            EXPECT_EQ(negated.variable(), VariableId{5});
            EXPECT_TRUE(negated.is_negated());
        }

        TEST(LiteralTest, NegatingALiteralFlipsItAndTwiceGivesItBack)
        {
            const Literal plain = BinaryVariable(VariableId{2});

            EXPECT_TRUE((!plain).is_negated());
            EXPECT_FALSE((!!plain).is_negated());
            EXPECT_EQ((!!plain).variable(), VariableId{2});
        }

        TEST(LiteralTest, ADefaultLiteralIsThePlainLiteralOfNoVariable)
        {
            const Literal literal;

            EXPECT_EQ(literal.variable(), VariableId{});
            EXPECT_FALSE(literal.is_negated());
        }

        TEST(LiteralTest, ABinaryVariableAppendsOneTermOfTheScale)
        {
            EXPECT_EQ(terms_of(BinaryVariable(VariableId{1})),
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{1}, .coefficient = 1.0}},
                          .constant = 0.0,
                      }));
        }

        TEST(LiteralTest, APlainLiteralAppendsItsVariable)
        {
            const Literal literal = BinaryVariable(VariableId{1});
            AppendedTerms appended;

            literal.append_to(appended, 3.0);

            EXPECT_EQ(appended,
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{1}, .coefficient = 3.0}},
                          .constant = 0.0,
                      }));
        }

        TEST(LiteralTest, ANegatedLiteralAppendsOneLessItsVariable)
        {
            const Literal literal = !BinaryVariable(VariableId{1});
            AppendedTerms appended;

            literal.append_to(appended, 3.0);

            EXPECT_EQ(appended,
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{1}, .coefficient = -3.0}},
                          .constant = 3.0,
                      }));
        }

        TEST(LiteralTest, ABinaryVariablePrintsAsItsIdThroughEachWay)
        {
            const BinaryVariable binary(VariableId{3});
            std::ostringstream stream;
            stream << binary;

            EXPECT_EQ(absl::StrCat(binary), "variable 3");
            EXPECT_EQ(std::format("{}", binary), "variable 3");
            EXPECT_EQ(std::format("{:<12}|", binary), "variable 3  |");
            EXPECT_EQ(stream.str(), "variable 3");
        }

        TEST(LiteralTest, ALiteralPrintsItsVariableAndWhetherItIsNegatedThroughEachWay)
        {
            const Literal plain = BinaryVariable(VariableId{3});
            const Literal negated = !plain;
            std::ostringstream stream;
            stream << negated;

            EXPECT_EQ(absl::StrCat(plain), "variable 3");
            EXPECT_EQ(absl::StrCat(negated), "not variable 3");
            EXPECT_EQ(std::format("{}", plain), "variable 3");
            EXPECT_EQ(std::format("{}", negated), "not variable 3");
            EXPECT_EQ(std::format("{:>16}", negated), "  not variable 3");
            EXPECT_EQ(stream.str(), "not variable 3");
            EXPECT_EQ(absl::StrCat(Literal{}), "no variable");
            EXPECT_EQ(absl::StrCat(!Literal{}), "no variable");
            EXPECT_EQ(std::format("{}", !Literal{}), "no variable");
        }

    } // namespace
} // namespace hylix
