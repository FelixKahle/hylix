// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <format>
#include <set>
#include <sstream>
#include <string_view>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/method.h"
#include "hylix/solve/setting_words.h"

namespace hylix
{
    namespace
    {

        static_assert(WordEnum<Method>);

        TEST(MethodTest, EachMethodHasTheWordOfHighs)
        {
            EXPECT_EQ(word_of(Method::kChoose), "choose");
            EXPECT_EQ(word_of(Method::kSimplex), "simplex");
            EXPECT_EQ(word_of(Method::kBarrier), "ipm");
            EXPECT_EQ(word_of(Method::kBarrierIpx), "ipx");
            EXPECT_EQ(word_of(Method::kFirstOrder), "pdlp");
            EXPECT_EQ(word_of(Method::kFirstOrderHiPdlp), "hipdlp");
        }

        TEST(MethodTest, TheWordsAreSixAndDistinct)
        {
            std::set<std::string_view> words;
            for (const SettingWord<Method>& entry : setting_words(std::type_identity<Method>{}))
            {
                words.insert(entry.word);
            }

            EXPECT_EQ(words.size(), std::size_t{6});
            EXPECT_EQ(setting_words(std::type_identity<Method>{}).size(), std::size_t{6});
        }

        TEST(MethodTest, AMethodIsFoundByItsWord)
        {
            EXPECT_EQ(value_of_word<Method>("simplex"), Method::kSimplex);
            EXPECT_EQ(value_of_word<Method>("hipdlp"), Method::kFirstOrderHiPdlp);
        }

        TEST(MethodTest, AMethodPrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << Method::kBarrier;

            EXPECT_EQ(absl::StrCat(Method::kSimplex), "simplex");
            EXPECT_EQ(std::format("{}", Method::kFirstOrder), "pdlp");
            EXPECT_EQ(std::format("{:>4}", Method::kBarrierIpx), " ipx");
            EXPECT_EQ(stream.str(), "ipm");
        }

        TEST(MethodTest, AValueThatIsNoMethodPrintsAsItsNumber)
        {
            EXPECT_EQ(absl::StrCat(static_cast<Method>(9)), "9");
            EXPECT_EQ(std::format("{}", static_cast<Method>(9)), "9");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(MethodDeathTest, AWordNotOfTheTableEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(value_of_word<Method>("hipo")),
                         "called `value_of_word` with the word `hipo`, which is none of the 6 words of its enum");
        }
#endif

    } // namespace
} // namespace hylix
