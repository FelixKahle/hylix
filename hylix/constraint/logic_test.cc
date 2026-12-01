// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <forward_list>
#include <iterator>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/constraint/literal_sum.h"
#include "hylix/constraint/logic.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/evaluation.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/counting_new.h"
#include "hylix/testing/terms_of.h"
#include "hylix/testing/truth_table.h"

namespace hylix
{
    // An iterator over literals that can walk its range once only: an input iterator and no forward one. Its members
    // are declared and not defined: only the concepts ask for them. It stands outside the anonymous namespace, where a
    // member that is declared and never used is no warning.
    class InputLiteralIterator
    {
    public:
        using iterator_concept = std::input_iterator_tag;
        using value_type = Literal;
        using difference_type = std::ptrdiff_t;

        Literal operator*() const;
        InputLiteralIterator& operator++();
        void operator++(int);
        friend bool operator==(const InputLiteralIterator&, std::default_sentinel_t);
    };

    // A range of literals that can be walked once only.
    class InputLiterals
    {
    public:
        [[nodiscard]] InputLiteralIterator begin() const;
        [[nodiscard]] std::default_sentinel_t end() const;
    };

    namespace
    {

        using ::hylix::testing::allocations_on_this_thread;
        using ::hylix::testing::AppendedTerm;
        using ::hylix::testing::AppendedTerms;
        using ::hylix::testing::terms_of;
        using ::hylix::testing::truth_table;
        using ::hylix::testing::TruthRow;

        const BinaryVariable kA(VariableId{0});
        const BinaryVariable kB(VariableId{1});
        const BinaryVariable kC(VariableId{2});

        // Whether `at_least_one(arguments...)` is an expression. Each is asked through a concept, since outside a
        // template a requirement that cannot be met is an error and not an answer.
        template<typename... Arguments>
        concept TakenByAtLeastOne = requires { at_least_one(std::declval<Arguments>()...); };

        // Whether `at_least(count, arguments...)` is an expression.
        template<typename... Arguments>
        concept TakenByAtLeast = requires { at_least(std::size_t{1}, std::declval<Arguments>()...); };

        // Whether `implies(left, right)` is an expression.
        template<typename L, typename R>
        concept TakenByImplies = requires { implies(std::declval<L>(), std::declval<R>()); };

        // Whether `at_least_one({first, second})`, of a braced list, is an expression.
        template<typename T>
        concept TakesABracedList = requires(T first, T second) { at_least_one({first, second}); };

        // A continuous variable is refused by the helper itself, alone, in a range, or beside a binary one.
        static_assert(TakenByAtLeastOne<std::vector<Literal>&> && TakenByAtLeastOne<BinaryVariable, Literal>);
        static_assert(!TakenByAtLeastOne<std::vector<Variable>&> && !TakenByAtLeastOne<std::vector<Variable>>);
        static_assert(!TakenByAtLeastOne<Variable> && !TakenByAtLeastOne<BinaryVariable, Variable>);
        static_assert(!TakenByAtLeast<std::vector<Variable>&> && !TakenByAtLeast<Variable, Variable>);
        static_assert(TakenByAtLeast<std::array<BinaryVariable, 3>&> && TakenByAtLeast<Literal, Literal, Literal>);
        static_assert(!TakenByImplies<Variable, BinaryVariable> && !TakenByImplies<Literal, Variable>);
        static_assert(TakenByImplies<BinaryVariable, Literal>);

        // Whether `left <= right` is an expression.
        template<typename L, typename R>
        concept ComparedByAtMost = requires { std::declval<L>() <= std::declval<R>(); };

        // Whether `left >= right` is an expression.
        template<typename L, typename R>
        concept ComparedByAtLeast = requires { std::declval<L>() >= std::declval<R>(); };

        // Whether `left == right` is an expression.
        template<typename L, typename R>
        concept ComparedForEquality = requires { std::declval<L>() == std::declval<R>(); };

        // A helper gives a closed constraint, which is compared with nothing.
        template<typename C>
        concept ComparedWithAnything = ComparedByAtMost<C, int> || ComparedByAtLeast<C, int> ||
            ComparedForEquality<C, int> || ComparedByAtMost<int, C> || ComparedByAtLeast<int, C> ||
            ComparedByAtMost<C, Variable> || ComparedByAtLeast<C, C> || ComparedForEquality<C, C>;

        static_assert(!ComparedWithAnything<decltype(at_least_one(kA, kB))>);
        static_assert(!ComparedWithAnything<decltype(at_most(1, std::declval<std::vector<Literal>&>()))>);
        static_assert(!ComparedWithAnything<decltype(exactly_one(std::declval<std::vector<Literal>>()))>);
        static_assert(!ComparedWithAnything<decltype(implies(kA, kB))>);
        static_assert(!ComparedWithAnything<decltype(equivalent(kA, kB))>);
        static_assert(decltype(at_least(2, kA, kB, kC))::kChainState == Chain::kClosed);
        // Nor a range of anything else, nor one that can be walked once only, nor no literal at all.
        static_assert(!TakenByAtLeastOne<std::vector<int>&> && !TakenByAtLeastOne<int>);
        static_assert(std::ranges::input_range<InputLiterals> && !std::ranges::forward_range<InputLiterals>);
        static_assert(LiteralLike<std::ranges::range_reference_t<InputLiterals>>);
        static_assert(!TakenByAtLeastOne<InputLiterals&> && !TakenByAtLeastOne<InputLiterals>);
        static_assert(!TakenByAtLeast<InputLiterals&>);
        static_assert(!TakenByAtLeastOne<>);
        // There is no form of a braced list: it would die with its statement.
        static_assert(!TakesABracedList<BinaryVariable> && !TakesABracedList<Literal>);

        // The type each helper gives: literals written as arguments are held by value; a range is held as `sum`
        // holds it.
        static_assert(std::same_as<decltype(at_least_one(kA)), LinearConstraint<Literal>>);
        static_assert(std::same_as<decltype(at_least_one(kA, !kB)), LinearConstraint<Addition<Literal, Literal>>>);
        static_assert(std::same_as<decltype(exactly(2, kA, kB, kC)),
                                   LinearConstraint<Addition<Addition<Literal, Literal>, Literal>>>);
        static_assert(
            std::same_as<decltype(at_most_one(std::declval<std::vector<Literal>&>())),
                         LinearConstraint<Summation<std::ranges::ref_view<std::vector<Literal>>, AsLiteral>>>);
        static_assert(
            std::same_as<decltype(at_most_one(std::declval<std::vector<Literal>>())),
                         LinearConstraint<Summation<std::ranges::owning_view<std::vector<Literal>>, AsLiteral>>>);
        static_assert(std::same_as<decltype(implies(kA, kB)), LinearConstraint<Addition<Literal, Scaled<Literal>>>>);
        static_assert(
            std::same_as<decltype(equivalent(kA, !kB)), LinearConstraint<Addition<Literal, Scaled<Literal>>>>);
        static_assert(std::is_trivially_copyable_v<decltype(at_least_one(kA, !kB, kC))>);

        // The term of `coefficient · variable`.
        AppendedTerm term_of(const BinaryVariable variable, const double coefficient)
        {
            return AppendedTerm{
                .variable = variable.id(),
                .coefficient = coefficient,
            };
        }

        TEST(LogicTest, EachHelperOfArgumentsBuildsItsRow)
        {
            const AppendedTerms a_not_b_c{
                .terms = {term_of(kA, 1.0), term_of(kB, -1.0), term_of(kC, 1.0)},
                .constant = 1.0,
            };

            EXPECT_EQ(terms_of(at_least_one(kA, !kB, kC).expression()), a_not_b_c);
            EXPECT_EQ(at_least_one(kA, !kB, kC).bounds(), Bounds::at_least(1));
            EXPECT_EQ(terms_of(at_most_one(kA, !kB, kC).expression()), a_not_b_c);
            EXPECT_EQ(at_most_one(kA, !kB, kC).bounds(), Bounds::at_most(1));
            EXPECT_EQ(terms_of(exactly_one(kA, !kB, kC).expression()), a_not_b_c);
            EXPECT_EQ(exactly_one(kA, !kB, kC).bounds(), Bounds::equal(1));
            EXPECT_EQ(terms_of(at_least(2, kA, !kB, kC).expression()), a_not_b_c);
            EXPECT_EQ(at_least(2, kA, !kB, kC).bounds(), Bounds::at_least(2));
            EXPECT_EQ(terms_of(at_most(2, kA, !kB, kC).expression()), a_not_b_c);
            EXPECT_EQ(at_most(2, kA, !kB, kC).bounds(), Bounds::at_most(2));
            EXPECT_EQ(terms_of(exactly(3, kA, !kB, kC).expression()), a_not_b_c);
            EXPECT_EQ(exactly(3, kA, !kB, kC).bounds(), Bounds::equal(3));
        }

        TEST(LogicTest, EachHelperOfARangeBuildsItsRow)
        {
            const std::vector<Literal> literals = {kA, !kB, kC};
            const AppendedTerms a_not_b_c{
                .terms = {term_of(kA, 1.0), term_of(kB, -1.0), term_of(kC, 1.0)},
                .constant = 1.0,
            };

            EXPECT_EQ(terms_of(at_least_one(literals).expression()), a_not_b_c);
            EXPECT_EQ(at_least_one(literals).bounds(), Bounds::at_least(1));
            EXPECT_EQ(at_most_one(literals).bounds(), Bounds::at_most(1));
            EXPECT_EQ(exactly_one(literals).bounds(), Bounds::equal(1));
            EXPECT_EQ(terms_of(at_least(2, literals).expression()), a_not_b_c);
            EXPECT_EQ(at_least(2, literals).bounds(), Bounds::at_least(2));
            EXPECT_EQ(at_most(2, literals).bounds(), Bounds::at_most(2));
            EXPECT_EQ(exactly(0, literals).bounds(), Bounds::equal(0));
        }

        TEST(LogicTest, ImpliesAndEquivalentCompareTheirTwoLiterals)
        {
            const AppendedTerms a_less_not_b{
                .terms = {term_of(kA, 1.0), term_of(kB, 1.0)},
                .constant = -1.0,
            };

            EXPECT_EQ(terms_of(implies(kA, !kB).expression()), a_less_not_b);
            EXPECT_EQ(implies(kA, !kB).bounds(), Bounds::at_most(0));
            EXPECT_EQ(terms_of(equivalent(kA, !kB).expression()), a_less_not_b);
            EXPECT_EQ(equivalent(kA, !kB).bounds(), Bounds::equal(0));
        }

        TEST(LogicTest, ANegatedLiteralCarriesItsConstantIntoTheRow)
        {
            // `at_least_one(a, !b)` is the row `a - b >= 0` once the model moves the constant into the bound.
            const auto clause = at_least_one(kA, !kB);

            EXPECT_EQ(terms_of(clause.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kA, 1.0), term_of(kB, -1.0)},
                          .constant = 1.0,
                      }));
            EXPECT_EQ(clause.bounds().shifted(-terms_of(clause.expression()).constant), Bounds::at_least(0));
        }

        TEST(LogicTest, AnEmptyRangeGivesTheRowOfNoLiterals)
        {
            const std::vector<Literal> none;

            EXPECT_EQ(terms_of(at_least_one(none).expression()), AppendedTerms{});
            // No literal is at least one: a row that holds nowhere.
            EXPECT_FALSE(at_least_one(none).bounds().contains(0.0));
            EXPECT_TRUE(at_most_one(none).bounds().contains(0.0));
            EXPECT_FALSE(exactly_one(none).bounds().contains(0.0));
            EXPECT_TRUE(at_least(0, none).bounds().contains(0.0));
            EXPECT_TRUE(exactly(0, none).bounds().contains(0.0));
        }

        TEST(LogicTest, ARangeOfTheCallerIsViewedAndAnRvalueRangeOwned)
        {
            std::vector<Literal> literals = {kA};
            const auto viewed = at_least_one(literals);
            const auto owned = at_least_one(std::vector<Literal>{kB, kC});

            literals.push_back(kC);

            EXPECT_EQ(terms_of(viewed.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kA, 1.0), term_of(kC, 1.0)},
                          .constant = 0.0,
                      }));
            EXPECT_EQ(terms_of(owned.expression()),
                      (AppendedTerms{
                          .terms = {term_of(kB, 1.0), term_of(kC, 1.0)},
                          .constant = 0.0,
                      }));
        }

        TEST(LogicTest, AHelperTakesAnyForwardRangeOfLiterals)
        {
            const std::array<BinaryVariable, 2> binaries = {kA, kB};
            const std::forward_list<Literal> listed = {!kA, kC};

            EXPECT_EQ(terms_of(at_most_one(binaries).expression()), terms_of(kA + kB));
            EXPECT_EQ(terms_of(at_most_one(listed).expression()), terms_of(!kA + kC));
            EXPECT_EQ(terms_of(at_most_one(binaries | std::views::take(1)).expression()), terms_of(kA));
        }

        TEST(LogicTest, AClauseOfArgumentsAllocatesNothing)
        {
            const auto before = allocations_on_this_thread();
            const auto clause = at_least_one(kA, !kB, kC);
            const double value = evaluate(clause.expression(), truth_table(3)[2]);
            const auto after = allocations_on_this_thread();

            EXPECT_EQ(after - before, testing::Allocations{});
            EXPECT_EQ(value, 0.0);
        }

        TEST(LogicTest, AConstraintOfLiteralsPrints)
        {
            std::ostringstream stream;
            stream << implies(kA, kB);

            EXPECT_EQ(absl::StrCat(at_least_one(kA, !kB)), "variable 0 - variable 1 + 1 >= 1");
            EXPECT_EQ(stream.str(), "variable 0 - variable 1 <= 0");
        }

        // The literals of positions `0` to `count - 1`, each the variable of its position, negated where bit
        // `position` of `negated` is set.
        std::vector<Literal> literals_of(const std::size_t count, const std::size_t negated)
        {
            std::vector<Literal> literals;
            for (std::size_t position = 0; position < count; ++position)
            {
                const BinaryVariable variable(VariableId{position});
                const bool is_negated = ((negated >> position) & 1U) != 0;
                literals.push_back(is_negated ? !variable : Literal(variable));
            }
            return literals;
        }

        // How many of `literals` are 1 where their variables take the values of `row`.
        std::size_t true_count(const std::vector<Literal>& literals, const TruthRow& row)
        {
            std::size_t count = 0;
            for (const Literal literal : literals)
            {
                const bool variable_is_one = row.is_one(literal.variable().value());
                if (variable_is_one != literal.is_negated())
                {
                    ++count;
                }
            }
            return count;
        }

        // A cardinality helper, by both of its forms, and the condition its name says. `count` is ignored by the
        // helpers that have none of their own.
        struct AtLeastOneCase
        {
            static constexpr bool kTakesCount = false;
            static constexpr std::string_view kName = "at_least_one";
            static bool holds(const std::size_t true_count, [[maybe_unused]] const std::size_t count)
            {
                return true_count >= 1;
            }
            template<typename R>
                requires(LiteralRange<R>)
            static auto of_range([[maybe_unused]] const std::size_t count, R&& literals)
            {
                return at_least_one(std::forward<R>(literals));
            }
            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            static auto of_arguments([[maybe_unused]] const std::size_t count, const Ls&... literals)
            {
                return at_least_one(literals...);
            }
        };

        struct AtMostOneCase
        {
            static constexpr bool kTakesCount = false;
            static constexpr std::string_view kName = "at_most_one";
            static bool holds(const std::size_t true_count, [[maybe_unused]] const std::size_t count)
            {
                return true_count <= 1;
            }
            template<typename R>
                requires(LiteralRange<R>)
            static auto of_range([[maybe_unused]] const std::size_t count, R&& literals)
            {
                return at_most_one(std::forward<R>(literals));
            }
            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            static auto of_arguments([[maybe_unused]] const std::size_t count, const Ls&... literals)
            {
                return at_most_one(literals...);
            }
        };

        struct ExactlyOneCase
        {
            static constexpr bool kTakesCount = false;
            static constexpr std::string_view kName = "exactly_one";
            static bool holds(const std::size_t true_count, [[maybe_unused]] const std::size_t count)
            {
                return true_count == 1;
            }
            template<typename R>
                requires(LiteralRange<R>)
            static auto of_range([[maybe_unused]] const std::size_t count, R&& literals)
            {
                return exactly_one(std::forward<R>(literals));
            }
            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            static auto of_arguments([[maybe_unused]] const std::size_t count, const Ls&... literals)
            {
                return exactly_one(literals...);
            }
        };

        struct AtLeastCase
        {
            static constexpr bool kTakesCount = true;
            static constexpr std::string_view kName = "at_least";
            static bool holds(const std::size_t true_count, const std::size_t count)
            {
                return true_count >= count;
            }
            template<typename R>
                requires(LiteralRange<R>)
            static auto of_range(const std::size_t count, R&& literals)
            {
                return at_least(count, std::forward<R>(literals));
            }
            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            static auto of_arguments(const std::size_t count, const Ls&... literals)
            {
                return at_least(count, literals...);
            }
        };

        struct AtMostCase
        {
            static constexpr bool kTakesCount = true;
            static constexpr std::string_view kName = "at_most";
            static bool holds(const std::size_t true_count, const std::size_t count)
            {
                return true_count <= count;
            }
            template<typename R>
                requires(LiteralRange<R>)
            static auto of_range(const std::size_t count, R&& literals)
            {
                return at_most(count, std::forward<R>(literals));
            }
            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            static auto of_arguments(const std::size_t count, const Ls&... literals)
            {
                return at_most(count, literals...);
            }
        };

        struct ExactlyCase
        {
            static constexpr bool kTakesCount = true;
            static constexpr std::string_view kName = "exactly";
            static bool holds(const std::size_t true_count, const std::size_t count)
            {
                return true_count == count;
            }
            template<typename R>
                requires(LiteralRange<R>)
            static auto of_range(const std::size_t count, R&& literals)
            {
                return exactly(count, std::forward<R>(literals));
            }
            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            static auto of_arguments(const std::size_t count, const Ls&... literals)
            {
                return exactly(count, literals...);
            }
        };

        // A case of the typed test of the cardinality helpers.
        template<typename Case>
        concept CardinalityCase = requires(std::size_t number, std::vector<Literal>& literals) {
            { Case::kTakesCount } -> std::convertible_to<bool>;
            { Case::kName } -> std::convertible_to<std::string_view>;
            { Case::holds(number, number) } -> std::same_as<bool>;
            { Case::of_range(number, literals) } -> Constraint;
        };

        // Calls the form of arguments of a case's helper with the literals of a `std::array`, unpacked.
        template<typename Case>
            requires(CardinalityCase<Case>)
        struct ArgumentsCall
        {
            std::size_t count = 0;

            template<typename... Ls>
                requires((LiteralLike<Ls> && ...))
            auto operator()(const Ls&... literals) const
            {
                return Case::of_arguments(count, literals...);
            }
        };

        // The counts a case's helper is checked with for `literal_count` literals: every count from 0 to one past the
        // literals where it takes one, the count 1 where it does not.
        template<typename Case>
            requires(CardinalityCase<Case>)
        std::vector<std::size_t> counts_of(const std::size_t literal_count)
        {
            if (!Case::kTakesCount)
            {
                return {1};
            }
            std::vector<std::size_t> counts;
            for (std::size_t count = 0; count <= literal_count + 1; ++count)
            {
                counts.push_back(count);
            }
            return counts;
        }

        // Checks that the row of `constraint` holds at each row of the truth table of `literals.size()` literals
        // exactly where the case's condition holds of the literals.
        template<typename Case, typename C>
            requires(CardinalityCase<Case> && Constraint<C>)
        void expect_holds_exactly_where_the_condition_holds(const C& constraint, const std::vector<Literal>& literals,
                                                            const std::size_t count)
        {
            for (const TruthRow row : truth_table(literals.size()))
            {
                const bool row_holds = constraint.bounds().contains(evaluate(constraint.expression(), row));

                EXPECT_EQ(row_holds, Case::holds(true_count(literals, row), count))
                    << Case::kName << " with count " << count << " of " << absl::StrCat(constraint) << " at "
                    << absl::StrCat(row);
            }
        }

        // Checks the form of arguments of a case's helper over `kLiteralCount` literals, every way of negating them
        // and every count.
        template<typename Case, std::size_t kLiteralCount>
            requires(CardinalityCase<Case> && kLiteralCount >= 1)
        void expect_the_argument_form_holds()
        {
            for (std::size_t negated = 0; negated < (std::size_t{1} << kLiteralCount); ++negated)
            {
                const std::vector<Literal> literals = literals_of(kLiteralCount, negated);
                std::array<Literal, kLiteralCount> arguments;
                std::ranges::copy(literals, arguments.begin());

                for (const std::size_t count : counts_of<Case>(kLiteralCount))
                {
                    const auto constraint = std::apply(ArgumentsCall<Case>{.count = count}, arguments);
                    expect_holds_exactly_where_the_condition_holds<Case>(constraint, literals, count);
                }
            }
        }

        // Names each instance of the typed test by its case.
        class CardinalityCaseNames
        {
        public:
            template<typename Case>
                requires(CardinalityCase<Case>)
            [[nodiscard]] static std::string GetName([[maybe_unused]] const int position)
            {
                return std::string(Case::kName);
            }
        };

        // Every cardinality helper, by truth table.
        template<typename Case>
            requires(CardinalityCase<Case>)
        class CardinalityTruthTableTest : public ::testing::Test
        {
        };

        using CardinalityCases =
            ::testing::Types<AtLeastOneCase, AtMostOneCase, ExactlyOneCase, AtLeastCase, AtMostCase, ExactlyCase>;
        TYPED_TEST_SUITE(CardinalityTruthTableTest, CardinalityCases, CardinalityCaseNames);

        TYPED_TEST(CardinalityTruthTableTest, TheRangeFormHoldsExactlyWhereItsNameSays)
        {
            for (std::size_t literal_count = 0; literal_count <= 4; ++literal_count)
            {
                for (std::size_t negated = 0; negated < (std::size_t{1} << literal_count); ++negated)
                {
                    const std::vector<Literal> literals = literals_of(literal_count, negated);

                    for (const std::size_t count : counts_of<TypeParam>(literal_count))
                    {
                        const auto constraint = TypeParam::of_range(count, literals);
                        expect_holds_exactly_where_the_condition_holds<TypeParam>(constraint, literals, count);
                    }
                }
            }
        }

        TYPED_TEST(CardinalityTruthTableTest, TheArgumentFormHoldsExactlyWhereItsNameSays)
        {
            expect_the_argument_form_holds<TypeParam, 1>();
            expect_the_argument_form_holds<TypeParam, 2>();
            expect_the_argument_form_holds<TypeParam, 3>();
            expect_the_argument_form_holds<TypeParam, 4>();
        }

        TEST(LogicTest, ImpliesAndEquivalentHoldExactlyWhereTheirNamesSay)
        {
            for (std::size_t negated = 0; negated < 4; ++negated)
            {
                const std::vector<Literal> literals = literals_of(2, negated);
                const auto implication = implies(literals[0], literals[1]);
                const auto equivalence = equivalent(literals[0], literals[1]);

                for (const TruthRow row : truth_table(2))
                {
                    const bool first = row.is_one(0) != literals[0].is_negated();
                    const bool second = row.is_one(1) != literals[1].is_negated();

                    EXPECT_EQ(implication.bounds().contains(evaluate(implication.expression(), row)), !first || second)
                        << absl::StrCat(implication) << " at " << absl::StrCat(row);
                    EXPECT_EQ(equivalence.bounds().contains(evaluate(equivalence.expression(), row)), first == second)
                        << absl::StrCat(equivalence) << " at " << absl::StrCat(row);
                }
            }
        }

    } // namespace
} // namespace hylix
