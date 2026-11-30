// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting_words.h"

namespace hylix
{
    namespace
    {

        static_assert(WordEnum<OnOffChoose>);

        TEST(OnOffChooseTest, EachChoiceHasTheWordOfHighs)
        {
            EXPECT_EQ(word_of(OnOffChoose::kOff), "off");
            EXPECT_EQ(word_of(OnOffChoose::kChoose), "choose");
            EXPECT_EQ(word_of(OnOffChoose::kOn), "on");
            EXPECT_EQ(setting_words(std::type_identity<OnOffChoose>{}).size(), std::size_t{3});
        }

        TEST(OnOffChooseTest, AChoiceIsFoundByItsWord)
        {
            EXPECT_EQ(value_of_word<OnOffChoose>("on"), OnOffChoose::kOn);
        }

        TEST(OnOffChooseTest, AChoicePrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << OnOffChoose::kOn;

            EXPECT_EQ(absl::StrCat(OnOffChoose::kOff), "off");
            EXPECT_EQ(std::format("{:<7}|", OnOffChoose::kChoose), "choose |");
            EXPECT_EQ(stream.str(), "on");
        }

    } // namespace
} // namespace hylix
