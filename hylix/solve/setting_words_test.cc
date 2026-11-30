// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/setting_words.h"

namespace hylix
{
    namespace
    {

        // An enum HiGHS would know by strings.
        enum class Speed
        {
            kSlow,
            kFast,
        };

        constexpr std::array<SettingWord<Speed>, 2> kSpeedWords = {{
            {.value = Speed::kSlow, .word = "slow"},
            {.value = Speed::kFast, .word = "fast"},
        }};

        [[nodiscard]] constexpr std::span<const SettingWord<Speed>> setting_words(std::type_identity<Speed> /*of*/)
        {
            return kSpeedWords;
        }

        // Prints a speed as the enums of the settings do.
        template<typename Sink>
            requires(StringifySink<Sink>)
        void AbslStringify(Sink& sink, const Speed speed)
        {
            stringify_word_enum(sink, speed);
        }

        // An enum with no table.
        enum class Untabled
        {
            kOne,
        };

        static_assert(WordEnum<Speed>);
        static_assert(!WordEnum<Untabled> && !WordEnum<int>);
        static_assert(word_of(Speed::kFast) == std::optional<std::string_view>("fast"));
        static_assert(value_of_word<Speed>("slow") == Speed::kSlow);

        TEST(SettingWordsTest, EachEnumeratorHasTheWordOfItsRow)
        {
            EXPECT_EQ(word_of(Speed::kSlow), "slow");
            EXPECT_EQ(word_of(Speed::kFast), "fast");
        }

        TEST(SettingWordsTest, AValueThatIsNoEnumeratorHasNoWord)
        {
            EXPECT_EQ(word_of(static_cast<Speed>(7)), std::nullopt);
        }

        TEST(SettingWordsTest, AnEnumeratorPrintsAsItsWordAndAnyOtherValueAsItsNumber)
        {
            EXPECT_EQ(absl::StrCat(Speed::kFast), "fast");
            EXPECT_EQ(absl::StrCat(static_cast<Speed>(7)), "7");
        }

        TEST(SettingWordsTest, AnEnumeratorIsFoundByItsWord)
        {
            EXPECT_EQ(value_of_word<Speed>("fast"), Speed::kFast);
        }

#if HYLIX_ASSERTIONS_ON
        TEST(SettingWordsDeathTest, AWordNotOfTheTableEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(value_of_word<Speed>("medium")),
                         "called `value_of_word` with the word `medium`, which is none of the 2 words of its enum");
        }
#endif

    } // namespace
} // namespace hylix
