// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/settings/iis.h"

namespace hylix
{
    namespace
    {

        static_assert(
            std::same_as<decltype(IisSettings::kStrategy), const Setting<Flags<IisStrategy>, IisStrategyAsBits>>);
        static_assert(CheckedCodec<IisStrategyAsBits, Flags<IisStrategy>>);
        static_assert(std::same_as<decltype(IisSettings::kTimeLimit), const Setting<Limit<Seconds>>>);

        TEST(IisSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(IisSettings::kStrategy.name(), "iis_strategy");
            EXPECT_EQ(IisSettings::kTimeLimit.name(), "iis_time_limit");
        }

        TEST(IisStrategyTest, EachStrategyIsTheBitOfHighsAndPrintsAsItsName)
        {
            std::ostringstream stream;
            stream << IisStrategy::kRelaxation;

            EXPECT_EQ(static_cast<std::int32_t>(IisStrategy::kFromLp), 2);
            EXPECT_EQ(static_cast<std::int32_t>(IisStrategy::kIrreducible), 4);
            EXPECT_EQ(static_cast<std::int32_t>(IisStrategy::kColumnPriority), 8);
            EXPECT_EQ(static_cast<std::int32_t>(IisStrategy::kRelaxation), 16);
            EXPECT_EQ(setting_codes(std::type_identity<IisStrategy>{}).size(), 4U);
            EXPECT_EQ(absl::StrCat(Flags<IisStrategy>{IisStrategy::kIrreducible, IisStrategy::kFromLp}),
                      "{from_lp, irreducible}");
            EXPECT_EQ(std::format("{}", IisStrategy::kColumnPriority), "column_priority");
            EXPECT_EQ(stream.str(), "relaxation");
        }

        // A set with a bit of no enumerator is refused where it is made, by a check a release build does not pay
        // for; there it prints the bit as its number.
#if !HYLIX_ASSERTIONS_ON
        TEST(IisStrategyTest, ABitOfNoEnumeratorPrintsAsItsNumber)
        {
            const Flags<IisStrategy> strategy{IisStrategy::kFromLp, static_cast<IisStrategy>(1)};

            EXPECT_EQ(absl::StrCat(strategy), "{1, from_lp}");
        }
#endif

        // HiGHS goes past the light test for any set that is not empty, and stops at an assertion of its own where it
        // then has neither an elastic form to solve nor a subsystem to reduce.
        TEST(IisStrategyAsBitsTest, ItAdmitsTheEmptySetAndEverySetThatSearchesOrReduces)
        {
            EXPECT_TRUE(IisStrategyAsBits::admits(Flags<IisStrategy>{}));
            EXPECT_TRUE(IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kFromLp}));
            EXPECT_TRUE(IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kIrreducible}));
            EXPECT_TRUE(
                IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kColumnPriority}));
            EXPECT_TRUE(
                IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kIrreducible, IisStrategy::kRelaxation}));
            EXPECT_FALSE(IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kColumnPriority}));
            EXPECT_FALSE(IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kRelaxation}));
            EXPECT_FALSE(
                IisStrategyAsBits::admits(Flags<IisStrategy>{IisStrategy::kColumnPriority, IisStrategy::kRelaxation}));
        }

        TEST(IisStrategyAsBitsTest, ASetTravelsAsItsBits)
        {
            const Flags<IisStrategy> strategy{IisStrategy::kFromLp, IisStrategy::kIrreducible};

            EXPECT_EQ(IisStrategyAsBits::encode(strategy), 6);
            EXPECT_EQ(IisStrategyAsBits::decode(6), strategy);
            EXPECT_EQ(IisStrategyAsBits::decode(0), Flags<IisStrategy>{});
        }

#if HYLIX_ASSERTIONS_ON
        TEST(IisStrategyAsBitsDeathTest, ASetThatNeitherSearchesNorReducesEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(IisStrategyAsBits::encode(Flags<IisStrategy>{IisStrategy::kRelaxation})),
                         "called `IisStrategyAsBits::encode` with \\{relaxation\\}, which is not empty and holds "
                         "neither from_lp nor irreducible");
        }
#endif

        TEST(IisStrategyTest, TheEmptySetPrintsAsEmptyBraces)
        {
            EXPECT_EQ(absl::StrCat(Flags<IisStrategy>{}), "{}");
        }

    } // namespace
} // namespace hylix
