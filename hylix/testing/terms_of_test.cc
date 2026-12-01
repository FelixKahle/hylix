// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <sstream>
#include <utility>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/terms_of.h"

namespace hylix::testing
{
    namespace
    {

        // An expression that appends a fixed list: `2 variable 0`, `-1 variable 1`, then the constant 3, then
        // `4 variable 0`, each scaled.
        class FixedExpression
        {
        public:
            template<typename Sink>
                requires(TermSink<Sink>)
            void append_to(Sink& sink, const double scale) const
            {
                sink.add_term(VariableId{0}, 2.0 * scale);
                sink.add_term(VariableId{1}, -1.0 * scale);
                sink.add_constant(3.0 * scale);
                sink.add_term(VariableId{0}, 4.0 * scale);
            }
        };

        static_assert(LinearExpression<FixedExpression>);
        static_assert(TermSink<AppendedTerms>);

        TEST(TermsOfTest, TermsOfKeepsEveryTermInTheOrderAppendedAndAddsUpTheConstant)
        {
            const AppendedTerms expected{
                .terms =
                    {
                        AppendedTerm{.variable = VariableId{0}, .coefficient = 2.0},
                        AppendedTerm{.variable = VariableId{1}, .coefficient = -1.0},
                        AppendedTerm{.variable = VariableId{0}, .coefficient = 4.0},
                    },
                .constant = 3.0,
            };

            EXPECT_EQ(terms_of(FixedExpression{}), expected);
        }

        TEST(TermsOfTest, TwoListsDifferWhereAnOrderACoefficientOrTheConstantDiffers)
        {
            const AppendedTerms appended = terms_of(FixedExpression{});

            AppendedTerms reordered = appended;
            std::swap(reordered.terms[0], reordered.terms[1]);
            AppendedTerms rescaled = appended;
            rescaled.terms[2].coefficient = 5.0;
            AppendedTerms shifted = appended;
            shifted.constant = 0.0;

            EXPECT_NE(appended, reordered);
            EXPECT_NE(appended, rescaled);
            EXPECT_NE(appended, shifted);
        }

        TEST(TermsOfTest, AListPrintsItsTermsAndItsConstant)
        {
            const AppendedTerms appended = terms_of(FixedExpression{});
            std::ostringstream stream;
            stream << appended;

            EXPECT_EQ(absl::StrCat(appended), "[2 variable 0, -1 variable 1, 4 variable 0] + 3");
            EXPECT_EQ(stream.str(), "[2 variable 0, -1 variable 1, 4 variable 0] + 3");
            EXPECT_EQ(absl::StrCat(AppendedTerms{}), "[] + 0");
        }

    } // namespace
} // namespace hylix::testing
