// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstdint>
#include <format>
#include <functional>
#include <initializer_list>
#include <ranges>
#include <span>
#include <sstream>
#include <type_traits>
#include <vector>

#include "absl/hash/hash.h"
#include "absl/hash/hash_testing.h"
#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;

        enum class Part : std::int32_t
        {
            kFirst = 1,
            kSecond = 2,
            kThird = 8,
        };

        constexpr std::array<SettingCode<Part>, 3> kPartCodes = {{
            {.value = Part::kFirst, .name = "first"},
            {.value = Part::kSecond, .name = "second"},
            {.value = Part::kThird, .name = "third"},
        }};

        [[nodiscard]] constexpr std::span<const SettingCode<Part>> setting_codes(std::type_identity<Part> /*of*/)
        {
            return kPartCodes;
        }

        // An enum whose codes are not single bits.
        enum class Pace : std::int32_t
        {
            kSlow = 0,
            kFast = 3,
        };

        constexpr std::array<SettingCode<Pace>, 2> kPaceCodes = {{
            {.value = Pace::kSlow, .name = "slow"},
            {.value = Pace::kFast, .name = "fast"},
        }};

        [[nodiscard]] constexpr std::span<const SettingCode<Pace>> setting_codes(std::type_identity<Pace> /*of*/)
        {
            return kPaceCodes;
        }

        // Whether `Flags<E>` can be named.
        template<typename E>
        concept HasFlags = requires { typename Flags<E>; };

        static_assert(HasFlags<Part>);
        static_assert(!HasFlags<Pace> && !HasFlags<int>);
        static_assert(std::ranges::forward_range<Flags<Part>> && std::ranges::sized_range<Flags<Part>>);
        // A walk is made by its set alone.
        static_assert(!std::constructible_from<FlagsIterator<Part>, std::uint32_t>);
        // A braced list of flags is the set it lists.
        static_assert(std::convertible_to<std::initializer_list<Part>, Flags<Part>>);
        static_assert(std::ranges::view<Flags<Part>>);
        static_assert(std::ranges::borrowed_range<Flags<Part>>);
        static_assert(std::same_as<std::ranges::range_value_t<Flags<Part>>, Part>);
        static_assert(std::is_trivially_copyable_v<Flags<Part>>);
        static_assert(!std::convertible_to<Part, Flags<Part>>);
        static_assert(std::same_as<decltype(Flags<Part>{} | Flags<Part>{}), Flags<Part>>);
        static_assert(std::same_as<decltype(Flags<Part>{} & Flags<Part>{}), Flags<Part>>);

        TEST(FlagsTest, AnEmptySetHasNoEnumerator)
        {
            const Flags<Part> none;

            EXPECT_FALSE(none.has(Part::kFirst));
            EXPECT_TRUE(none.empty());
            EXPECT_EQ(none.begin(), none.end());
        }

        TEST(FlagsTest, ASetHasTheEnumeratorsItIsMadeOf)
        {
            const Flags<Part> parts{Part::kFirst, Part::kThird};

            EXPECT_TRUE(parts.has(Part::kFirst));
            EXPECT_FALSE(parts.has(Part::kSecond));
            EXPECT_TRUE(parts.has(Part::kThird));
            EXPECT_FALSE(parts.empty());
        }

        TEST(FlagsTest, TheSizeOfASetIsTheCountOfItsEnumerators)
        {
            EXPECT_EQ(Flags<Part>{}.size(), 0U);
            EXPECT_EQ((Flags<Part>{Part::kFirst, Part::kThird, Part::kFirst}).size(), 2U);
            EXPECT_EQ(std::ranges::size(Flags<Part>{Part::kSecond}), 1U);
        }

        TEST(FlagsTest, SetsHashByTheirEnumerators)
        {
            EXPECT_TRUE(absl::VerifyTypeImplementsAbslHashCorrectly({
                Flags<Part>{},
                Flags<Part>{Part::kFirst},
                Flags<Part>{Part::kSecond, Part::kThird},
                Flags<Part>{Part::kFirst, Part::kSecond, Part::kThird},
            }));
            EXPECT_EQ(std::hash<Flags<Part>>{}(Flags<Part>{Part::kFirst}),
                      absl::Hash<Flags<Part>>{}(Flags<Part>{Part::kFirst}));
        }

        TEST(FlagsTest, ASetWalksItsEnumeratorsInTheOrderOfTheirBits)
        {
            const Flags<Part> parts{Part::kThird, Part::kFirst};

            std::vector<Part> walked;
            for (const Part part : parts)
            {
                walked.push_back(part);
            }

            EXPECT_THAT(walked, ElementsAre(Part::kFirst, Part::kThird));
        }

        TEST(FlagsTest, SetsCombineAndMeet)
        {
            const Flags<Part> left{Part::kFirst, Part::kSecond};
            const Flags<Part> right{Part::kSecond, Part::kThird};

            EXPECT_EQ(left | right, (Flags<Part>{Part::kFirst, Part::kSecond, Part::kThird}));
            EXPECT_EQ(left & right, Flags<Part>{Part::kSecond});
            EXPECT_EQ(left & Flags<Part>{Part::kThird}, Flags<Part>{});
            EXPECT_NE(left, right);
        }

        TEST(FlagsTest, ASetPrintsItsNamesInBracesThroughEachWay)
        {
            const Flags<Part> parts{Part::kThird, Part::kFirst};
            std::ostringstream stream;
            stream << parts;

            EXPECT_EQ(absl::StrCat(parts), "{first, third}");
            EXPECT_EQ(absl::StrCat(Flags<Part>{}), "{}");
            EXPECT_EQ(std::format("{}", Flags<Part>{Part::kSecond}), "{second}");
            EXPECT_EQ(std::format("{:>9}", Flags<Part>{Part::kSecond}), " {second}");
            EXPECT_EQ(stream.str(), "{first, third}");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(FlagsDeathTest, AValueThatIsNoEnumeratorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Flags<Part>{Part::kFirst, static_cast<Part>(4)}),
                         "called `Flags::Flags` with 4, which is no enumerator of its enum");
        }

        TEST(FlagsDeathTest, ReadingAWalkThatHasEndedEndsTheProgram)
        {
            const Flags<Part> none;

            EXPECT_DEATH(static_cast<void>(*none.begin()),
                         "called `FlagsIterator::operator\\*` on a walk that has ended");
        }
#endif

    } // namespace
} // namespace hylix
