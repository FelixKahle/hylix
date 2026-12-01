// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/typed_index.h"

namespace hylix
{
    namespace
    {

        using ::testing::Pair;
        using ::testing::UnorderedElementsAre;

        // One type per index space: a variable is no constraint, and neither is a bare number, either way.
        static_assert(!std::is_convertible_v<VariableId, ConstraintId>);
        static_assert(!std::is_convertible_v<ConstraintId, VariableId>);
        static_assert(!std::is_constructible_v<VariableId, ConstraintId>);
        static_assert(!std::is_constructible_v<ConstraintId, VariableId>);
        static_assert(!std::is_convertible_v<std::size_t, VariableId>);
        static_assert(!std::is_convertible_v<VariableId, std::size_t>);
        static_assert(!std::is_convertible_v<std::size_t, ConstraintId>);
        static_assert(!std::is_convertible_v<ConstraintId, std::size_t>);

        // Two spaces give two types, as two hand-written classes would: no conversion, no comparison and no making
        // of one from the other, either way.
        template<typename A, typename B>
        concept Interchangeable = std::convertible_to<A, B> || std::constructible_from<A, B> ||
            requires(const A& first, const B& second) { first == second; } ||
            requires(const A& first, const B& second) { first < second; };

        static_assert(!Interchangeable<VariableId, ConstraintId> && !Interchangeable<ConstraintId, VariableId>);
        static_assert(Interchangeable<VariableId, VariableId>);
        static_assert(!std::same_as<VariableId, ConstraintId>);

        static_assert(Id<VariableId>);
        static_assert(Id<ConstraintId>);
        static_assert(!Id<std::size_t>);
        static_assert(!Id<int>);
        static_assert(!Id<double>);

    } // namespace

    // A space defined as the library defines its own.
    HYLIX_DEFINE_INDEX_SPACE(CrateSpace, CrateId, "crate");

    namespace
    {

        static_assert(IndexSpace<CrateSpace> && Id<CrateId>);
        static_assert(std::same_as<CrateId, TypedId<CrateSpace>> && CrateSpace::kName == "crate");
        static_assert(!std::same_as<CrateId, VariableId> && !std::same_as<CrateId, ConstraintId>);
        static_assert(!Interchangeable<CrateId, VariableId> && !Interchangeable<ConstraintId, CrateId>);

        TEST(IdsTest, AnIdOfASpaceTheMacroDefinesPrintsWithItsWord)
        {
            std::ostringstream stream;
            stream << CrateId{4};

            EXPECT_EQ(absl::StrCat(CrateId{4}), "crate 4");
            EXPECT_EQ(std::format("{}", CrateId{}), "no crate");
            EXPECT_EQ(stream.str(), "crate 4");
        }

    } // namespace

    // A tag whose name is a `std::string_view`, as a tag's is.
    struct NamedSpace
    {
        static constexpr std::string_view kName = "named";
    };

    // A tag whose name is a pointer to characters.
    struct PointerNamedSpace
    {
        static constexpr const char* kName = "pointer";
    };

    // A tag whose name is a member of each value, not of the type.
    struct InstanceNamedSpace
    {
        std::string_view kName = "instance"; // NOLINT(readability-identifier-naming): the clause this case breaks.
    };

    // A tag with no name.
    struct NamelessSpace
    {
    };

    namespace
    {

        static_assert(IndexSpace<VariableSpace> && IndexSpace<ConstraintSpace> && IndexSpace<NamedSpace>);
        static_assert(!IndexSpace<PointerNamedSpace>);
        static_assert(!IndexSpace<InstanceNamedSpace>);
        static_assert(!IndexSpace<NamelessSpace>);
        static_assert(!IndexSpace<int>);

        // A space of the caller's own is an id like the library's, and prints with its name.
        static_assert(Id<TypedId<NamedSpace>>);

        TEST(IdsTest, AnIdOfAnySpacePrintsWithTheNameOfItsSpace)
        {
            EXPECT_EQ(absl::StrCat(TypedId<NamedSpace>{2}), "named 2");
            EXPECT_EQ(absl::StrCat(TypedId<NamedSpace>{}), "no named");
            EXPECT_EQ(std::format("{}", TypedId<NamedSpace>{2}), "named 2");
        }

    } // namespace

    // The types below each break one clause of `Id` and keep every other, so that each clause is held by a
    // case of its own. Their members are declared and not defined: only the concept asks for them. They stand
    // outside the anonymous namespace, where a member that is declared and never used is no warning.

    // Made from a `std::size_t` without being asked to.
    class ImplicitlyMade
    {
    public:
        ImplicitlyMade() = default;
        ImplicitlyMade(std::size_t value); // NOLINT(google-explicit-constructor): the clause this case breaks.
        [[nodiscard]] std::size_t value() const;
        friend bool operator==(ImplicitlyMade, ImplicitlyMade) = default;
        friend std::strong_ordering operator<=>(ImplicitlyMade, ImplicitlyMade) = default;

    private:
        std::size_t value_ = 0;
    };

    // Becomes a `std::size_t` without being asked to.
    class ImplicitlyRead
    {
    public:
        ImplicitlyRead() = default;
        explicit ImplicitlyRead(std::size_t value);
        operator std::size_t() const; // NOLINT(google-explicit-constructor): the clause this case breaks.
        [[nodiscard]] std::size_t value() const;
        friend bool operator==(ImplicitlyRead, ImplicitlyRead) = default;
        friend std::strong_ordering operator<=>(ImplicitlyRead, ImplicitlyRead) = default;

    private:
        std::size_t value_ = 0;
    };

    // Gives its value back as an `int`.
    class ValueOfInt
    {
    public:
        ValueOfInt() = default;
        explicit ValueOfInt(std::size_t value);
        [[nodiscard]] int value() const;
        friend bool operator==(ValueOfInt, ValueOfInt) = default;
        friend std::strong_ordering operator<=>(ValueOfInt, ValueOfInt) = default;

    private:
        std::size_t value_ = 0;
    };

    // Compares for equality and has no order.
    class Unordered
    {
    public:
        Unordered() = default;
        explicit Unordered(std::size_t value);
        [[nodiscard]] std::size_t value() const;
        friend bool operator==(Unordered, Unordered) = default;

    private:
        std::size_t value_ = 0;
    };

    // Ordered, but only weakly: `<` and the others exist, and `<=>` gives no `std::strong_ordering`.
    class WeaklyOrdered
    {
    public:
        WeaklyOrdered() = default;
        explicit WeaklyOrdered(std::size_t value);
        [[nodiscard]] std::size_t value() const;
        friend bool operator==(WeaklyOrdered, WeaklyOrdered) = default;
        friend std::weak_ordering operator<=>(WeaklyOrdered, WeaklyOrdered) = default;

    private:
        std::size_t value_ = 0;
    };

    // Has no default value.
    class WithoutDefault
    {
    public:
        explicit WithoutDefault(std::size_t value);
        [[nodiscard]] std::size_t value() const;
        friend bool operator==(WithoutDefault, WithoutDefault) = default;
        friend std::strong_ordering operator<=>(WithoutDefault, WithoutDefault) = default;

    private:
        std::size_t value_;
    };

    // Made from an `int` alone, so that `I{value}` of a `std::size_t` narrows and is no expression, though
    // `I(value)` is.
    class MadeFromInt
    {
    public:
        MadeFromInt() = default;
        explicit MadeFromInt(int value);
        [[nodiscard]] std::size_t value() const;
        friend bool operator==(MadeFromInt, MadeFromInt) = default;
        friend std::strong_ordering operator<=>(MadeFromInt, MadeFromInt) = default;

    private:
        std::size_t value_ = 0;
    };

    namespace
    {

        static_assert(!Id<ImplicitlyMade>);
        static_assert(!Id<ImplicitlyRead>);
        static_assert(!Id<ValueOfInt>);
        static_assert(!Id<Unordered>);
        static_assert(!Id<WeaklyOrdered>);
        static_assert(!Id<WithoutDefault>);
        static_assert(!Id<MadeFromInt>);
        // The case is narrower than a missing constructor: the parentheses make one.
        static_assert(std::constructible_from<MadeFromInt, std::size_t>);
        // The weak case has every comparison; it lacks only the strong order.
        static_assert(std::totally_ordered<WeaklyOrdered>);

        // `std::format` takes an id wherever it takes a value, a range of ids among them.
        static_assert(std::formattable<VariableId, char>);
        static_assert(std::formattable<ConstraintId, char>);

        static_assert(std::is_trivially_copyable_v<VariableId>);
        static_assert(std::is_trivially_copyable_v<ConstraintId>);

        static_assert(VariableId{3}.value() == 3);
        static_assert(ConstraintId{5}.value() == 5);
        // A default-made id names nothing: it holds the largest value, which no model gives.
        static_assert(VariableId{}.value() == std::numeric_limits<std::size_t>::max());
        static_assert(ConstraintId{}.value() == std::numeric_limits<std::size_t>::max());

        // Whether `left == right` is an expression. It is asked through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename L, typename R>
        concept ComparedForEquality = requires(const L& left, const R& right) { left == right; };

        // Whether `left < right` is an expression.
        template<typename L, typename R>
        concept ComparedByOrder = requires(const L& left, const R& right) { left < right; };

        // Ids of two index spaces do not compare, and neither does an id with a bare number.
        static_assert(ComparedForEquality<VariableId, VariableId>);
        static_assert(!ComparedForEquality<VariableId, ConstraintId>);
        static_assert(!ComparedForEquality<VariableId, std::size_t>);
        static_assert(!ComparedForEquality<std::size_t, ConstraintId>);
        static_assert(ComparedByOrder<ConstraintId, ConstraintId>);
        static_assert(!ComparedByOrder<VariableId, ConstraintId>);
        static_assert(!ComparedByOrder<ConstraintId, std::size_t>);

        // The order of two ids is the strong order of their values.
        static_assert(std::same_as<decltype(VariableId{1} <=> VariableId{2}), std::strong_ordering>);
        static_assert(std::same_as<decltype(ConstraintId{1} <=> ConstraintId{2}), std::strong_ordering>);

        TEST(IdsTest, IdsCompareAndOrderByTheirValues)
        {
            EXPECT_EQ(VariableId{4}, VariableId{4});
            EXPECT_NE(VariableId{4}, VariableId{5});
            EXPECT_LT(VariableId{2}, VariableId{10});
            EXPECT_GT(ConstraintId{10}, ConstraintId{2});
            EXPECT_EQ(ConstraintId{7} <=> ConstraintId{7}, std::strong_ordering::equal);
            EXPECT_EQ(ConstraintId{6} <=> ConstraintId{7}, std::strong_ordering::less);
        }

        TEST(IdsTest, ADefaultIdEqualsAnotherAndDiffersFromTheFirst)
        {
            EXPECT_EQ(VariableId{}, VariableId{});
            EXPECT_NE(VariableId{}, VariableId{0});
            EXPECT_EQ(ConstraintId{}, ConstraintId{});
            EXPECT_NE(ConstraintId{}, ConstraintId{0});
            // It orders after every id a model gives.
            EXPECT_GT(VariableId{}, VariableId{4'096});
        }

        TEST(IdsTest, AnIdGivesBackTheValueItWasMadeFrom)
        {
            const std::array<std::size_t, 4> values = {0, 1, 4'096, std::numeric_limits<std::size_t>::max()};

            for (const std::size_t value : values)
            {
                EXPECT_EQ(VariableId{value}.value(), value);
                EXPECT_EQ(ConstraintId{value}.value(), value);
            }
        }

        // One case of the text of an id: the type, the value it is made from, the text it prints as, that text set
        // right in fourteen characters, the text of a default-made id, and the name of the case.
        struct VariableText
        {
            using Type = VariableId;
            static constexpr std::size_t kValue = 3;
            static constexpr std::string_view kText = "variable 3";
            static constexpr std::string_view kTextRightOfFourteen = "    variable 3";
            static constexpr std::string_view kNoneText = "no variable";
            static constexpr std::string_view kName = "variable_id";
        };

        struct ConstraintText
        {
            using Type = ConstraintId;
            static constexpr std::size_t kValue = 5;
            static constexpr std::string_view kText = "constraint 5";
            static constexpr std::string_view kTextRightOfFourteen = "  constraint 5";
            static constexpr std::string_view kNoneText = "no constraint";
            static constexpr std::string_view kName = "constraint_id";
        };

        // A case of the typed test of the text of an id.
        template<typename Case>
        concept TextCase = Id<typename Case::Type> && requires {
            { Case::kValue } -> std::convertible_to<std::size_t>;
            { Case::kText } -> std::convertible_to<std::string_view>;
            { Case::kTextRightOfFourteen } -> std::convertible_to<std::string_view>;
            { Case::kNoneText } -> std::convertible_to<std::string_view>;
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

        // The text of every id, through each of the three ways it prints.
        template<typename Case>
            requires(TextCase<Case>)
        class IdTextTest : public ::testing::Test
        {
        };

        using TextCases = ::testing::Types<VariableText, ConstraintText>;
        TYPED_TEST_SUITE(IdTextTest, TextCases, TextCaseNames);

        TYPED_TEST(IdTextTest, StrCatPrintsTheText)
        {
            const typename TypeParam::Type id{TypeParam::kValue};

            EXPECT_EQ(absl::StrCat(id), TypeParam::kText);
        }

        TYPED_TEST(IdTextTest, StdFormatPrintsTheText)
        {
            const typename TypeParam::Type id{TypeParam::kValue};

            EXPECT_EQ(std::format("{}", id), TypeParam::kText);
        }

        TYPED_TEST(IdTextTest, StdFormatTakesTheSpecificationOfAString)
        {
            const typename TypeParam::Type id{TypeParam::kValue};

            EXPECT_EQ(std::format("{:>14}", id), TypeParam::kTextRightOfFourteen);
        }

        TYPED_TEST(IdTextTest, AStreamPrintsTheText)
        {
            const typename TypeParam::Type id{TypeParam::kValue};
            std::ostringstream stream;

            stream << id;

            EXPECT_EQ(stream.str(), TypeParam::kText);
        }

        TYPED_TEST(IdTextTest, ADefaultIdPrintsAsNoneThroughEachWay)
        {
            const typename TypeParam::Type id;
            std::ostringstream stream;

            stream << id;

            EXPECT_EQ(absl::StrCat(id), TypeParam::kNoneText);
            EXPECT_EQ(std::format("{}", id), TypeParam::kNoneText);
            EXPECT_EQ(stream.str(), TypeParam::kNoneText);
        }

        TEST(IdsTest, StdFormatPrintsARangeOfIds)
        {
            const std::vector<VariableId> variables = {VariableId{0}, VariableId{2}};
            const std::vector<ConstraintId> constraints = {ConstraintId{7}};

            EXPECT_EQ(std::format("{}", variables), "[variable 0, variable 2]");
            EXPECT_EQ(std::format("{}", constraints), "[constraint 7]");
        }

        TEST(IdsTest, EqualIdsHashAlike)
        {
            EXPECT_EQ(absl::Hash<VariableId>{}(VariableId{5}), absl::Hash<VariableId>{}(VariableId{5}));
            EXPECT_NE(absl::Hash<VariableId>{}(VariableId{5}), absl::Hash<VariableId>{}(VariableId{6}));
            EXPECT_EQ(absl::Hash<ConstraintId>{}(ConstraintId{9}), absl::Hash<ConstraintId>{}(ConstraintId{9}));
            EXPECT_NE(absl::Hash<ConstraintId>{}(ConstraintId{9}), absl::Hash<ConstraintId>{}(ConstraintId{10}));
        }

        TEST(IdsTest, StdHashHashesAsTheHookDoes)
        {
            EXPECT_EQ(std::hash<VariableId>{}(VariableId{5}), absl::Hash<VariableId>{}(VariableId{5}));
            EXPECT_EQ(std::hash<ConstraintId>{}(ConstraintId{5}), absl::Hash<ConstraintId>{}(ConstraintId{5}));
        }

        TEST(IdsTest, AnIdIsAKeyOfAStandardMap)
        {
            std::unordered_map<VariableId, int> by_variable;
            std::unordered_map<ConstraintId, int> by_constraint;

            for (std::size_t value = 0; value < 3; ++value)
            {
                by_variable[VariableId{value}] += 1;
                by_constraint[ConstraintId{value}] += 1;
            }
            by_variable[VariableId{1}] += 1;
            by_constraint[ConstraintId{2}] += 1;

            EXPECT_THAT(by_variable,
                        UnorderedElementsAre(Pair(VariableId{0}, 1), Pair(VariableId{1}, 2), Pair(VariableId{2}, 1)));
            EXPECT_THAT(
                by_constraint,
                UnorderedElementsAre(Pair(ConstraintId{0}, 1), Pair(ConstraintId{1}, 1), Pair(ConstraintId{2}, 2)));
        }

        TEST(IdsTest, AnIdIsAKeyOfAnAbseilMap)
        {
            absl::flat_hash_map<VariableId, int> by_variable;
            absl::flat_hash_map<ConstraintId, int> by_constraint;

            for (std::size_t value = 0; value < 3; ++value)
            {
                by_variable[VariableId{value}] += 1;
                by_constraint[ConstraintId{value}] += 1;
            }
            by_variable[VariableId{1}] += 1;
            by_constraint[ConstraintId{2}] += 1;

            EXPECT_THAT(by_variable,
                        UnorderedElementsAre(Pair(VariableId{0}, 1), Pair(VariableId{1}, 2), Pair(VariableId{2}, 1)));
            EXPECT_THAT(
                by_constraint,
                UnorderedElementsAre(Pair(ConstraintId{0}, 1), Pair(ConstraintId{1}, 1), Pair(ConstraintId{2}, 2)));
        }

    } // namespace
} // namespace hylix
