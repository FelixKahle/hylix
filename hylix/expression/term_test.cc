// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <format>
#include <limits>
#include <sstream>
#include <type_traits>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term.h"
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

        static_assert(LinearExpression<Term>);
        static_assert(std::is_trivially_copyable_v<Term> && sizeof(Term) == 16);
        // No value of a term means "no term".
        static_assert(!std::is_default_constructible_v<Term>);
        static_assert(std::formattable<Term, char>);

        // Whether `left == right` is an expression that answers `bool`.
        template<typename L, typename R>
        concept ComparedForABool = requires(const L& left, const R& right) {
            { left == right } -> std::same_as<bool>;
        };

        static_assert(!ComparedForABool<Term, Term>);

        TEST(TermTest, ATermGivesBackItsVariableAndCoefficient)
        {
            constexpr Term kTerm(VariableId{3}, 2.5);

            static_assert(kTerm.variable() == VariableId{3});
            static_assert(kTerm.coefficient() == 2.5);
            EXPECT_EQ(Term(VariableId{1}, -4.0).coefficient(), -4.0);
        }

        TEST(TermTest, ATermAppendsItsVariableWithItsCoefficientTimesTheScale)
        {
            const Term term(VariableId{3}, 2.5);
            AppendedTerms appended;

            term.append_to(appended, -2.0);

            EXPECT_EQ(appended,
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{3}, .coefficient = -5.0}},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(terms_of(term),
                      (AppendedTerms{
                          .terms = {AppendedTerm{.variable = VariableId{3}, .coefficient = 2.5}},
                          .constant = 0.0,
                      }));
        }

        TEST(TermTest, ATermPrintsItsCoefficientAndItsVariableThroughEachWay)
        {
            const Term term(VariableId{3}, 2.5);
            std::ostringstream stream;
            stream << term;

            EXPECT_EQ(absl::StrCat(term), "2.5 variable 3");
            EXPECT_EQ(std::format("{}", term), "2.5 variable 3");
            EXPECT_EQ(std::format("{:>16}", term), "  2.5 variable 3");
            EXPECT_EQ(stream.str(), "2.5 variable 3");
        }

        TEST(TermTest, ATermPrintsANegativeCoefficientWithItsSign)
        {
            EXPECT_EQ(absl::StrCat(Term(VariableId{0}, -2.0)), "-2 variable 0");
            EXPECT_EQ(absl::StrCat(Term(VariableId{}, 2.0)), "2 no variable");
        }

        TEST(TermTest, ATermOfCoefficientOnePrintsItsVariableAloneThroughEachWay)
        {
            const Term term(VariableId{3}, 1.0);
            std::ostringstream stream;
            stream << term;

            EXPECT_EQ(absl::StrCat(term), "variable 3");
            EXPECT_EQ(std::format("{}", term), "variable 3");
            EXPECT_EQ(stream.str(), "variable 3");
            EXPECT_EQ(absl::StrCat(Term(VariableId{}, 1.0)), "no variable");
        }

        TEST(TermTest, ATermOfCoefficientMinusOnePrintsItsVariableWithASignThroughEachWay)
        {
            const Term term(VariableId{3}, -1.0);
            std::ostringstream stream;
            stream << term;

            EXPECT_EQ(absl::StrCat(term), "-variable 3");
            EXPECT_EQ(std::format("{}", term), "-variable 3");
            EXPECT_EQ(stream.str(), "-variable 3");
        }

        TEST(TermTest, ATermOfACoefficientNearOnePrintsItsCoefficient)
        {
            EXPECT_EQ(absl::StrCat(Term(VariableId{0}, 1.0000001)), "1.0000001 variable 0");
            EXPECT_EQ(absl::StrCat(Term(VariableId{0}, -0.9999999)), "-0.9999999 variable 0");
        }

        TEST(TermTest, ATermPrintsItsCoefficientWithEveryDigit)
        {
            EXPECT_EQ(absl::StrCat(Term(VariableId{0}, 1.0000001)), "1.0000001 variable 0");
            EXPECT_EQ(absl::StrCat(Term(VariableId{1}, 123456789.0)), "123456789 variable 1");
            EXPECT_EQ(absl::StrCat(Term(VariableId{1}, -0.0)), "0 variable 1");
        }

        TEST(TermTest, StdFormatPrintsARangeOfTerms)
        {
            const std::vector<Term> terms = {Term(VariableId{0}, 1.0), Term(VariableId{2}, 0.5)};

            EXPECT_EQ(std::format("{}", terms), "[variable 0, 0.5 variable 2]");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(TermDeathTest, ATermOfAnInfiniteCoefficientEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Term(VariableId{1}, kInfinity)),
                         "called `Term::Term` with coefficient inf for variable 1");
        }

        TEST(TermDeathTest, ATermOfANanCoefficientEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Term(VariableId{1}, std::numeric_limits<double>::quiet_NaN())),
                         "called `Term::Term` with coefficient -?nan for variable 1");
        }
#endif

    } // namespace
} // namespace hylix
