// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cmath>
#include <concepts>
#include <format>
#include <functional>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    namespace
    {

        using ::testing::Pair;
        using ::testing::UnorderedElementsAre;

        static_assert(std::is_trivially_copyable_v<Bounds> && sizeof(Bounds) == 2 * sizeof(double));
        static_assert(std::equality_comparable<Bounds>);
        // Made by its makers alone: there is no default and no pair of numbers that becomes one.
        static_assert(!std::is_default_constructible_v<Bounds>);
        static_assert(!std::is_constructible_v<Bounds, double, double>);
        static_assert(std::formattable<Bounds, char>);

        TEST(BoundsTest, EachMakerGivesItsEnds)
        {
            EXPECT_EQ(Bounds::between(-1.5, 4).lower(), -1.5);
            EXPECT_EQ(Bounds::between(-1.5, 4).upper(), 4.0);
            EXPECT_EQ(Bounds::at_least(2).lower(), 2.0);
            EXPECT_EQ(Bounds::at_least(2).upper(), kInfinity);
            EXPECT_EQ(Bounds::at_most(3.25F).lower(), -kInfinity);
            EXPECT_EQ(Bounds::at_most(3.25F).upper(), 3.25);
            EXPECT_EQ(Bounds::equal(7).lower(), 7.0);
            EXPECT_EQ(Bounds::equal(7).upper(), 7.0);
            EXPECT_EQ(Bounds::free().lower(), -kInfinity);
            EXPECT_EQ(Bounds::free().upper(), kInfinity);
            EXPECT_EQ(Bounds::non_negative().lower(), 0.0);
            EXPECT_EQ(Bounds::non_negative().upper(), kInfinity);
        }

        TEST(BoundsTest, AnInfiniteEndIsTakenWhereItMeansNoBound)
        {
            EXPECT_EQ(Bounds::between(-kInfinity, kInfinity), Bounds::free());
            EXPECT_EQ(Bounds::between(-kInfinity, 5), Bounds::at_most(5));
            EXPECT_EQ(Bounds::between(5, kInfinity), Bounds::at_least(5));
            EXPECT_EQ(Bounds::at_least(-kInfinity), Bounds::free());
            EXPECT_EQ(Bounds::at_most(kInfinity), Bounds::free());
        }

        TEST(BoundsTest, ALowerEndAboveTheUpperIsTheEmptyIntervalAndNoFailure)
        {
            const Bounds empty = Bounds::between(5, 2);

            EXPECT_EQ(empty.lower(), 5.0);
            EXPECT_EQ(empty.upper(), 2.0);
            EXPECT_TRUE(empty.is_empty());
            EXPECT_FALSE(empty.contains(2.0));
            EXPECT_FALSE(empty.contains(3.5));
            EXPECT_FALSE(empty.contains(5.0));
            EXPECT_FALSE(empty.is_fixed());
            EXPECT_FALSE(empty.is_free());
        }

        TEST(BoundsTest, OneEndIsSetAloneAndTheOtherKept)
        {
            const Bounds oats = Bounds::between(0.0, 4.0);

            EXPECT_EQ(oats.with_upper(1.0), Bounds::between(0.0, 1.0));
            EXPECT_EQ(oats.with_lower(-2.0), Bounds::between(-2.0, 4.0));
            EXPECT_EQ(oats.with_upper(kInfinity), Bounds::at_least(0.0));
            EXPECT_EQ(Bounds::free().with_lower(3.0), Bounds::at_least(3.0));
            // A lower end above the upper is the empty interval, as `between` gives it.
            EXPECT_TRUE(oats.with_lower(5.0).is_empty());
        }

        TEST(BoundsTest, ThePredicatesAnswerForEachShape)
        {
            EXPECT_TRUE(Bounds::free().is_free());
            EXPECT_FALSE(Bounds::at_least(0).is_free());
            EXPECT_FALSE(Bounds::at_most(0).is_free());

            EXPECT_TRUE(Bounds::equal(3).is_fixed());
            EXPECT_TRUE(Bounds::between(3, 3).is_fixed());
            EXPECT_FALSE(Bounds::between(3, 4).is_fixed());
            EXPECT_FALSE(Bounds::free().is_fixed());

            EXPECT_FALSE(Bounds::equal(3).is_empty());
            EXPECT_FALSE(Bounds::free().is_empty());
            EXPECT_FALSE(Bounds::between(3, 4).is_empty());
        }

        TEST(BoundsTest, AnIntervalContainsItsEndsAndWhatLiesBetween)
        {
            const Bounds interval = Bounds::between(0, 10);

            EXPECT_TRUE(interval.contains(0.0));
            EXPECT_TRUE(interval.contains(4.5));
            EXPECT_TRUE(interval.contains(10.0));
            EXPECT_FALSE(interval.contains(-0.5));
            EXPECT_FALSE(interval.contains(10.5));
            EXPECT_TRUE(Bounds::free().contains(-1e300));
            EXPECT_TRUE(Bounds::at_most(1).contains(-kInfinity));
            EXPECT_TRUE(Bounds::equal(2).contains(2.0));
            EXPECT_FALSE(Bounds::equal(2).contains(2.000001));
        }

        TEST(BoundsTest, ShiftedMovesBothEndsAndKeepsAnInfiniteOne)
        {
            EXPECT_EQ(Bounds::between(0, 10).shifted(-3), Bounds::between(-3, 7));
            EXPECT_EQ(Bounds::at_most(7).shifted(2.5), Bounds::at_most(9.5));
            EXPECT_EQ(Bounds::at_least(1).shifted(-1), Bounds::at_least(0));
            EXPECT_EQ(Bounds::free().shifted(100), Bounds::free());
            EXPECT_EQ(Bounds::between(5, 2).shifted(1), Bounds::between(6, 3));
        }

        TEST(BoundsTest, IntersectedKeepsWhatBothContain)
        {
            EXPECT_EQ(Bounds::between(0, 10).intersected(Bounds::between(5, 20)), Bounds::between(5, 10));
            EXPECT_EQ(Bounds::at_least(2).intersected(Bounds::at_most(5)), Bounds::between(2, 5));
            EXPECT_EQ(Bounds::at_most(5).intersected(Bounds::at_most(3)), Bounds::at_most(3));
            EXPECT_EQ(Bounds::free().intersected(Bounds::equal(4)), Bounds::equal(4));
            EXPECT_EQ(Bounds::free().intersected(Bounds::free()), Bounds::free());
        }

        TEST(BoundsTest, IntersectedOfTwoThatDoNotMeetIsEmpty)
        {
            const Bounds apart = Bounds::between(0, 1).intersected(Bounds::between(3, 4));

            EXPECT_TRUE(apart.is_empty());
            EXPECT_EQ(apart, Bounds::between(3, 1));
            EXPECT_TRUE(Bounds::at_most(-1).intersected(Bounds::non_negative()).is_empty());
        }

        TEST(BoundsTest, BoundsCompareByTheirEnds)
        {
            EXPECT_EQ(Bounds::between(1, 2), Bounds::between(1, 2));
            EXPECT_NE(Bounds::between(1, 2), Bounds::between(1, 3));
            EXPECT_NE(Bounds::between(1, 2), Bounds::between(0, 2));
            EXPECT_EQ(Bounds::equal(0.0), Bounds::equal(-0.0));
        }

        // One case of the text of a bounds: the bounds, the text it prints as, and the name of the case.
        struct ClosedText
        {
            static Bounds make()
            {
                return Bounds::between(0, 10);
            }
            static constexpr std::string_view kText = "[0, 10]";
            static constexpr std::string_view kName = "closed";
        };

        struct LowerText
        {
            static Bounds make()
            {
                return Bounds::at_least(0);
            }
            static constexpr std::string_view kText = "[0, inf)";
            static constexpr std::string_view kName = "lower";
        };

        struct UpperText
        {
            static Bounds make()
            {
                return Bounds::at_most(2.5);
            }
            static constexpr std::string_view kText = "(-inf, 2.5]";
            static constexpr std::string_view kName = "upper";
        };

        struct FreeText
        {
            static Bounds make()
            {
                return Bounds::free();
            }
            static constexpr std::string_view kText = "(-inf, inf)";
            static constexpr std::string_view kName = "free";
        };

        struct FixedText
        {
            static Bounds make()
            {
                return Bounds::equal(3);
            }
            static constexpr std::string_view kText = "[3, 3]";
            static constexpr std::string_view kName = "fixed";
        };

        struct EmptyText
        {
            static Bounds make()
            {
                return Bounds::between(5, 2);
            }
            static constexpr std::string_view kText = "[5, 2]";
            static constexpr std::string_view kName = "empty";
        };

        struct ShortestText
        {
            static Bounds make()
            {
                return Bounds::between(-0.0, 0.1);
            }
            static constexpr std::string_view kText = "[0, 0.1]";
            static constexpr std::string_view kName = "shortest";
        };

        // A case of the typed test of the text of a bounds.
        template<typename Case>
        concept TextCase = requires {
            { Case::make() } -> std::same_as<Bounds>;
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

        // The text of every shape of bounds, through each of the three ways it prints.
        template<typename Case>
            requires(TextCase<Case>)
        class BoundsTextTest : public ::testing::Test
        {
        };

        using TextCases =
            ::testing::Types<ClosedText, LowerText, UpperText, FreeText, FixedText, EmptyText, ShortestText>;
        TYPED_TEST_SUITE(BoundsTextTest, TextCases, TextCaseNames);

        TYPED_TEST(BoundsTextTest, StrCatPrintsTheText)
        {
            EXPECT_EQ(absl::StrCat(TypeParam::make()), TypeParam::kText);
        }

        TYPED_TEST(BoundsTextTest, StdFormatPrintsTheText)
        {
            EXPECT_EQ(std::format("{}", TypeParam::make()), TypeParam::kText);
        }

        TYPED_TEST(BoundsTextTest, AStreamPrintsTheText)
        {
            std::ostringstream stream;

            stream << TypeParam::make();

            EXPECT_EQ(stream.str(), TypeParam::kText);
        }

        TEST(BoundsTest, StdFormatTakesTheSpecificationOfAString)
        {
            EXPECT_EQ(std::format("{:>9}", Bounds::between(0, 10)), "  [0, 10]");
        }

        TEST(BoundsTest, EqualBoundsHashAlike)
        {
            const absl::Hash<Bounds> hash;

            EXPECT_EQ(hash(Bounds::between(1, 2)), hash(Bounds::between(1, 2)));
            EXPECT_NE(hash(Bounds::between(1, 2)), hash(Bounds::between(1, 3)));
            EXPECT_NE(hash(Bounds::between(1, 2)), hash(Bounds::between(2, 1)));
            EXPECT_EQ(hash(Bounds::at_least(5)), hash(Bounds::between(5, kInfinity)));
        }

        TEST(BoundsTest, AZeroOfEitherSignHashesAlike)
        {
            const absl::Hash<Bounds> hash;
            const Bounds positive = Bounds::equal(0.0);
            const Bounds negative = Bounds::equal(-0.0);

            ASSERT_TRUE(std::signbit(negative.lower()));
            ASSERT_EQ(positive, negative);
            EXPECT_EQ(hash(positive), hash(negative));
            EXPECT_EQ(std::hash<Bounds>{}(positive), std::hash<Bounds>{}(negative));
            EXPECT_EQ(hash(Bounds::between(-0.0, 1)), hash(Bounds::between(0.0, 1)));
            EXPECT_EQ(hash(Bounds::between(-1, -0.0)), hash(Bounds::between(-1, 0.0)));
        }

        TEST(BoundsTest, StdHashHashesAsTheHookDoes)
        {
            EXPECT_EQ(std::hash<Bounds>{}(Bounds::between(1, 4)), absl::Hash<Bounds>{}(Bounds::between(1, 4)));
        }

        TEST(BoundsTest, BoundsAreAKeyOfAStandardMap)
        {
            std::unordered_map<Bounds, int> by_bounds;

            by_bounds[Bounds::between(0, 1)] += 1;
            by_bounds[Bounds::free()] += 1;
            by_bounds[Bounds::between(0, 1)] += 1;
            by_bounds[Bounds::equal(-0.0)] += 1;
            by_bounds[Bounds::equal(0.0)] += 1;

            EXPECT_THAT(by_bounds,
                        UnorderedElementsAre(Pair(Bounds::between(0, 1), 2), Pair(Bounds::free(), 1),
                                             Pair(Bounds::equal(0), 2)));
        }

        TEST(BoundsTest, BoundsAreAKeyOfAnAbseilMap)
        {
            absl::flat_hash_map<Bounds, int> by_bounds;

            by_bounds[Bounds::between(0, 1)] += 1;
            by_bounds[Bounds::free()] += 1;
            by_bounds[Bounds::between(0, 1)] += 1;
            by_bounds[Bounds::equal(-0.0)] += 1;
            by_bounds[Bounds::equal(0.0)] += 1;

            EXPECT_THAT(by_bounds,
                        UnorderedElementsAre(Pair(Bounds::between(0, 1), 2), Pair(Bounds::free(), 1),
                                             Pair(Bounds::equal(0), 2)));
        }

#if HYLIX_ASSERTIONS_ON
        // A number that is not a number, which the preconditions refuse.
        constexpr double kNan = std::numeric_limits<double>::quiet_NaN();

        TEST(BoundsDeathTest, OneEndSetToNanOrToTheWrongInfinityEndsTheProgram)
        {
            const Bounds oats = Bounds::between(0.0, 4.0);

            EXPECT_DEATH(static_cast<void>(oats.with_lower(kNan)), "called `Bounds::with_lower` with lower end nan");
            EXPECT_DEATH(static_cast<void>(oats.with_lower(kInfinity)),
                         "called `Bounds::with_lower` with lower end inf");
            EXPECT_DEATH(static_cast<void>(oats.with_upper(kNan)), "called `Bounds::with_upper` with upper end nan");
            EXPECT_DEATH(static_cast<void>(oats.with_upper(-kInfinity)),
                         "called `Bounds::with_upper` with upper end -inf");
        }

        TEST(BoundsDeathTest, BetweenOfANanLowerEndEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::between(kNan, 1)), "called `Bounds::between` with lower end nan");
        }

        TEST(BoundsDeathTest, BetweenOfANanUpperEndEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::between(0, kNan)), "called `Bounds::between` with upper end nan");
        }

        TEST(BoundsDeathTest, BetweenOfALowerEndAtInfinityEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::between(kInfinity, kInfinity)),
                         "called `Bounds::between` with lower end inf");
        }

        TEST(BoundsDeathTest, BetweenOfAnUpperEndAtMinusInfinityEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::between(0, -kInfinity)),
                         "called `Bounds::between` with upper end -inf");
        }

        TEST(BoundsDeathTest, AtLeastOfNanOrInfinityEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::at_least(kNan)), "called `Bounds::at_least` with lower end nan");
            EXPECT_DEATH(static_cast<void>(Bounds::at_least(kInfinity)),
                         "called `Bounds::at_least` with lower end inf");
        }

        TEST(BoundsDeathTest, AtMostOfNanOrMinusInfinityEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::at_most(kNan)), "called `Bounds::at_most` with upper end nan");
            EXPECT_DEATH(static_cast<void>(Bounds::at_most(-kInfinity)),
                         "called `Bounds::at_most` with upper end -inf");
        }

        TEST(BoundsDeathTest, EqualOfANumberThatIsNotFiniteEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::equal(kNan)), "called `Bounds::equal` with value nan");
            EXPECT_DEATH(static_cast<void>(Bounds::equal(kInfinity)), "called `Bounds::equal` with value inf");
            EXPECT_DEATH(static_cast<void>(Bounds::equal(-kInfinity)), "called `Bounds::equal` with value -inf");
        }

        TEST(BoundsDeathTest, ContainsOfNanEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::free().contains(kNan)), "called `Bounds::contains` with value nan");
        }

        TEST(BoundsDeathTest, ShiftedByANumberThatIsNotFiniteEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::free().shifted(kNan)), "called `Bounds::shifted` with amount nan");
            EXPECT_DEATH(static_cast<void>(Bounds::at_least(0).shifted(kInfinity)),
                         "called `Bounds::shifted` with amount inf");
        }

        TEST(BoundsDeathTest, ShiftedPastTheLargestNumberEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Bounds::at_least(1e308).shifted(1e308)),
                         "called `Bounds::shifted` with amount 1e\\+308, which takes the lower end 1e\\+308 to inf");
            EXPECT_DEATH(static_cast<void>(Bounds::at_most(-1e308).shifted(-1e308)),
                         "called `Bounds::shifted` with amount -1e\\+308, which takes the upper end -1e\\+308 to -inf");
        }
#endif

    } // namespace
} // namespace hylix
