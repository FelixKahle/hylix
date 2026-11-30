// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/printing.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    namespace
    {

        // An enum HiGHS would know by integer codes, one of them negative.
        enum class Pace : std::int32_t
        {
            kChoose = -1,
            kSlow = 0,
            kFast = 2,
        };

        constexpr std::array<SettingCode<Pace>, 3> kPaceCodes = {{
            {.value = Pace::kChoose, .name = "choose"},
            {.value = Pace::kSlow, .name = "slow"},
            {.value = Pace::kFast, .name = "fast"},
        }};

        [[nodiscard]] constexpr std::span<const SettingCode<Pace>> setting_codes(std::type_identity<Pace> /*of*/)
        {
            return kPaceCodes;
        }

        // An enum of single bits.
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

        // An enum whose underlying type is not HiGHS's integer.
        enum class Wide : std::int64_t
        {
            kOne = 1,
        };

        constexpr std::array<SettingCode<Wide>, 1> kWideCodes = {{
            {.value = Wide::kOne, .name = "one"},
        }};

        [[maybe_unused]] constexpr std::span<const SettingCode<Wide>> setting_codes(std::type_identity<Wide> /*of*/)
        {
            return kWideCodes;
        }

        // An enum with no table.
        enum class Untabled : std::int32_t
        {
            kOne = 1,
        };

        static_assert(CodeEnum<Pace> && CodeEnum<Part>);
        static_assert(!CodeEnum<Wide> && !CodeEnum<Untabled> && !CodeEnum<std::int32_t>);
        static_assert(BitEnum<Part>);
        static_assert(!BitEnum<Pace>);
        static_assert(name_of(Pace::kFast) == std::optional<std::string_view>("fast"));

        // Prints a pace as the enums of the settings do.
        template<typename Sink>
            requires(StringifySink<Sink>)
        void AbslStringify(Sink& sink, const Pace pace)
        {
            stringify_code_enum(sink, pace);
        }
        static_assert(is_code_of<Pace>(-1) && is_code_of<Pace>(2) && !is_code_of<Pace>(1));

        TEST(SettingCodesTest, EachEnumeratorHasTheNameOfItsRow)
        {
            EXPECT_EQ(name_of(Pace::kChoose), "choose");
            EXPECT_EQ(name_of(Pace::kSlow), "slow");
            EXPECT_EQ(name_of(Part::kThird), "third");
        }

        TEST(SettingCodesTest, AValueThatIsNoEnumeratorHasNoName)
        {
            EXPECT_EQ(name_of(static_cast<Pace>(1)), std::nullopt);
            // The value of no enumerator is what is tested.
            const Part no_part{}; // NOLINT(bugprone-invalid-enum-default-initialization)
            EXPECT_EQ(name_of(no_part), std::nullopt);
        }

        TEST(SettingCodesTest, AnEnumeratorPrintsAsItsNameAndAnyOtherValueAsItsNumber)
        {
            EXPECT_EQ(absl::StrCat(Pace::kChoose), "choose");
            EXPECT_EQ(absl::StrCat(static_cast<Pace>(1)), "1");
            EXPECT_EQ(absl::StrCat(static_cast<Pace>(-5)), "-5");
        }

        TEST(SettingCodesTest, ACodeIsOneOfTheEnumWhereARowHasIt)
        {
            EXPECT_TRUE(is_code_of<Pace>(0));
            EXPECT_FALSE(is_code_of<Pace>(-2));
            EXPECT_FALSE(is_code_of<Part>(3));
            EXPECT_TRUE(is_code_of<Part>(8));
        }

        TEST(SettingCodesTest, TheBitsOfAnEnumOfBitsAreTheUnionOfItsCodes)
        {
            EXPECT_EQ(every_bit_of<Part>(), 11);
        }

    } // namespace
} // namespace hylix
