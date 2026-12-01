// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <sstream>
#include <type_traits>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/linear_expression.h"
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

        static_assert(LinearExpression<Variable>);
        static_assert(std::is_trivially_copyable_v<Variable> && sizeof(Variable) == sizeof(std::size_t));
        static_assert(std::is_default_constructible_v<Variable>);
        // Made from an id only when asked to, and never read back as one without `id()`.
        static_assert(std::is_constructible_v<Variable, VariableId>);
        static_assert(!std::is_convertible_v<VariableId, Variable>);
        static_assert(!std::is_convertible_v<Variable, VariableId>);
        static_assert(!std::is_constructible_v<Variable, std::size_t>);
        static_assert(std::formattable<Variable, char>);

        // Whether `left == right` is an expression that answers `bool`. It is asked through a concept, since outside
        // a template a requirement that cannot be met is an error and not an answer.
        template<typename L, typename R>
        concept ComparedForABool = requires(const L& left, const R& right) {
            { left == right } -> std::same_as<bool>;
        };

        // A variable's `==` is a constraint's business: it never answers `bool`, and a variable is no key.
        static_assert(!ComparedForABool<Variable, Variable>);
        static_assert(!std::equality_comparable<Variable>);
        static_assert(!std::is_default_constructible_v<std::hash<Variable>>);

        TEST(VariableTest, AVariableGivesBackItsId)
        {
            constexpr Variable kVariable(VariableId{4});

            static_assert(kVariable.id() == VariableId{4});
            EXPECT_EQ(Variable(VariableId{9}).id(), VariableId{9});
        }

        TEST(VariableTest, ADefaultVariableHoldsTheIdThatNamesNothing)
        {
            constexpr Variable kVariable;

            static_assert(kVariable.id() == VariableId{});
            EXPECT_EQ(Variable{}.id(), VariableId{});
        }

        TEST(VariableTest, AVariableAppendsOneTermOfTheScale)
        {
            const Variable variable(VariableId{3});
            AppendedTerms appended;

            variable.append_to(appended, -2.5);

            EXPECT_EQ(appended,
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{3}, .coefficient = -2.5}},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(terms_of(variable),
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{3}, .coefficient = 1.0}},
                          .constant = 0.0,
                      }));
        }

        TEST(VariableTest, AVariablePrintsAsItsIdThroughEachWay)
        {
            const Variable variable(VariableId{3});
            std::ostringstream stream;
            stream << variable;

            EXPECT_EQ(absl::StrCat(variable), "variable 3");
            EXPECT_EQ(std::format("{}", variable), "variable 3");
            EXPECT_EQ(std::format("{:>12}", variable), "  variable 3");
            EXPECT_EQ(stream.str(), "variable 3");
        }

        TEST(VariableTest, ADefaultVariablePrintsAsNoVariable)
        {
            EXPECT_EQ(absl::StrCat(Variable{}), "no variable");
            EXPECT_EQ(std::format("{}", Variable{}), "no variable");
        }

        TEST(VariableTest, StdFormatPrintsARangeOfVariables)
        {
            const std::vector<Variable> variables = {Variable(VariableId{0}), Variable(VariableId{2})};

            EXPECT_EQ(std::format("{}", variables), "[variable 0, variable 2]");
        }

    } // namespace
} // namespace hylix
