// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The one writer of an expression's text: each variable by the name a reader gives it, or as it prints where it has
// none, in the order the expression appends its terms, with its constant last. With no names it is how a `LinExpr`
// prints; the model's `describe` hands it the names it holds.

#include <optional>
#include <string>
#include <string_view>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/expression_text.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    namespace
    {
        static_assert(NameReader<NoNames>);

        // The names of the variables 0 to 2: `x`, none, and `cap y`.
        struct SomeNames
        {
            [[nodiscard]] std::optional<std::string_view> operator()(const VariableId variable) const
            {
                switch (variable.value())
                {
                case 0:
                    return "x";
                case 2:
                    return "cap y";
                default:
                    return std::nullopt;
                }
            }
        };

        static_assert(NameReader<SomeNames>);

        // The text of `expression` with the names of `SomeNames`.
        std::string named_text(const LinExpr& expression)
        {
            std::string text;
            TextSink sink(text);
            write_expression(sink, expression, SomeNames{});
            return text;
        }

        TEST(ExpressionTextTest, EachTermIsWrittenAsAppendedWithItsNameOrItsId)
        {
            const Variable x{VariableId{0}};
            const Variable unnamed{VariableId{1}};

            EXPECT_EQ(named_text(LinExpr(2 * x - unnamed + x + 5)), "2 x - variable 1 + x + 5");
        }

        TEST(ExpressionTextTest, ACoefficientOfOneIsLeftOutAndASignLeads)
        {
            const Variable x{VariableId{0}};
            const Variable unnamed{VariableId{1}};
            const Variable cap{VariableId{2}};

            EXPECT_EQ(named_text(LinExpr(unnamed)), "variable 1");
            EXPECT_EQ(named_text(LinExpr(-x - 2.5 * cap - 3)), "-x - 2.5 cap y - 3");
        }

        TEST(ExpressionTextTest, AnExpressionOfNoTermIsItsConstant)
        {
            EXPECT_EQ(named_text(LinExpr()), "0");
            EXPECT_EQ(named_text(LinExpr(Variable(VariableId{0}) * 0.0 + 4)), "0 x + 4");
        }

        TEST(ExpressionTextTest, WithNoNamesItIsTheTextOfTheExpression)
        {
            const Variable x{VariableId{0}};
            const Variable unnamed{VariableId{1}};
            const Variable cap{VariableId{2}};
            const LinExpr expression(2 * x - unnamed + 0.5 * cap - 7);
            std::string text;
            TextSink sink(text);

            write_expression(sink, expression, NoNames{});

            EXPECT_EQ(text, absl::StrCat(expression));
            EXPECT_EQ(text, "2 variable 0 - variable 1 + 0.5 variable 2 - 7");
        }
    } // namespace
} // namespace hylix
