// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <limits>

#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"

namespace hylix
{
    namespace
    {

        constexpr double kInfinity = std::numeric_limits<double>::infinity();
        constexpr std::int32_t kLargestIndex = std::numeric_limits<std::int32_t>::max();

        // Limits of counts from 0, and from 1, to 100, and a count from -511 to 511.
        using LimitFromZero = LimitNoneAsMinusOne<0, 100>;
        using LimitFromOne = LimitNoneAsMinusOne<1, 100>;
        using Exponent = CountWithin<-511, 511>;

        static_assert(SettingCodecOf<LimitNoneAsNegativeInfinity, Limit<double>>);
        static_assert(SettingCodecOf<LimitFromZero, Limit<std::int32_t>>);
        static_assert(SettingCodecOf<LimitFromOne, Limit<std::int32_t>>);
        static_assert(SettingCodecOf<OnOffChooseAsCode, OnOffChoose>);
        static_assert(SettingCodecOf<Exponent, std::int32_t>);
        // The codecs that narrow the values of their type state the range they take.
        static_assert(CheckedCodec<LimitFromOne, Limit<std::int32_t>>);
        static_assert(CheckedCodec<Exponent, std::int32_t>);
        static_assert(CheckedCodec<OnOffChooseAsCode, OnOffChoose>);
        static_assert(!CheckedCodec<LimitNoneAsNegativeInfinity, Limit<double>> && !CheckedCodec<SwitchAsCode, bool>);
        static_assert(SettingCodecOf<SwitchAsCode, bool>);
        static_assert(std::same_as<LimitNoneAsNegativeInfinity::Encoded, double>);
        static_assert(std::same_as<LimitFromZero::Encoded, std::int32_t>);
        static_assert(std::same_as<OnOffChooseAsCode::Encoded, std::int32_t>);
        static_assert(std::same_as<SwitchAsCode::Encoded, std::int32_t>);

        TEST(LimitNoneAsNegativeInfinityTest, NoLimitTravelsAsTheNegativeInfinity)
        {
            EXPECT_EQ(LimitNoneAsNegativeInfinity::encode(Limit<double>::none()), -kInfinity);
            EXPECT_EQ(LimitNoneAsNegativeInfinity::decode(-kInfinity), Limit<double>::none());
        }

        TEST(LimitNoneAsNegativeInfinityTest, ALimitAtAValueTravelsAsTheValue)
        {
            EXPECT_EQ(LimitNoneAsNegativeInfinity::encode(Limit<double>::at(-3.5)), -3.5);
            EXPECT_EQ(LimitNoneAsNegativeInfinity::decode(12.0), Limit<double>::at(12.0));
        }

        TEST(LimitNoneAsMinusOneTest, NoLimitTravelsAsMinusOne)
        {
            EXPECT_EQ(LimitFromZero::encode(Limit<std::int32_t>::none()), -1);
            EXPECT_EQ(LimitFromOne::decode(-1), Limit<std::int32_t>::none());
        }

        TEST(LimitNoneAsMinusOneTest, ALimitAtAValueTravelsAsTheValue)
        {
            EXPECT_EQ(LimitFromZero::encode(Limit<std::int32_t>::at(0)), 0);
            EXPECT_EQ(LimitFromOne::encode(Limit<std::int32_t>::at(1)), 1);
            EXPECT_EQ(LimitFromZero::decode(25), Limit<std::int32_t>::at(25));
            EXPECT_EQ(LimitFromZero::encode(Limit<std::int32_t>::at(100)), 100);
            EXPECT_EQ(LimitFromZero::decode(kLargestIndex - 1), Limit<std::int32_t>::at(kLargestIndex - 1));
        }

        TEST(LimitNoneAsMinusOneTest, ItAdmitsNoneAndTheLimitsWithinItsRange)
        {
            EXPECT_TRUE(LimitFromOne::admits(Limit<std::int32_t>::none()));
            EXPECT_TRUE(LimitFromOne::admits(Limit<std::int32_t>::at(1)));
            EXPECT_TRUE(LimitFromOne::admits(Limit<std::int32_t>::at(100)));
            EXPECT_FALSE(LimitFromOne::admits(Limit<std::int32_t>::at(0)));
            EXPECT_FALSE(LimitFromOne::admits(Limit<std::int32_t>::at(101)));
            EXPECT_EQ((LimitFromOne::refusal()), "outside its range [1, 100]");
        }

        TEST(CountWithinTest, ACountWithinItsRangeTravelsAsItself)
        {
            EXPECT_EQ(Exponent::encode(-511), -511);
            EXPECT_EQ((Exponent::encode(511)), 511);
            EXPECT_EQ((Exponent::decode(7)), 7);
            EXPECT_TRUE((Exponent::admits(0)));
            EXPECT_FALSE((Exponent::admits(512)));
            EXPECT_EQ((Exponent::refusal()), "outside its range [-511, 511]");
        }

        TEST(OnOffChooseAsCodeTest, EachChoiceTravelsAsTheCodeOfHighs)
        {
            EXPECT_EQ(OnOffChooseAsCode::encode(OnOffChoose::kOff), -1);
            EXPECT_EQ(OnOffChooseAsCode::encode(OnOffChoose::kChoose), 0);
            EXPECT_EQ(OnOffChooseAsCode::encode(OnOffChoose::kOn), 1);
            EXPECT_EQ(OnOffChooseAsCode::decode(-1), OnOffChoose::kOff);
            EXPECT_EQ(OnOffChooseAsCode::decode(0), OnOffChoose::kChoose);
            EXPECT_EQ(OnOffChooseAsCode::decode(1), OnOffChoose::kOn);
        }

        TEST(SwitchAsCodeTest, ASwitchTravelsAsZeroOrOneAndAnyOtherCodeReadsAsOn)
        {
            EXPECT_EQ(SwitchAsCode::encode(false), 0);
            EXPECT_EQ(SwitchAsCode::encode(true), 1);
            EXPECT_FALSE(SwitchAsCode::decode(0));
            EXPECT_TRUE(SwitchAsCode::decode(1));
            EXPECT_TRUE(SwitchAsCode::decode(2));
        }

#if HYLIX_ASSERTIONS_ON
        TEST(LimitNoneAsMinusOneDeathTest, ALimitBelowTheLeastEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(LimitFromOne::encode(Limit<std::int32_t>::at(0))),
                         "called `LimitNoneAsMinusOne::encode` with a limit at 0, outside its range \\[1, 100\\]");
            EXPECT_DEATH(static_cast<void>(LimitFromOne::encode(Limit<std::int32_t>::at(101))),
                         "called `LimitNoneAsMinusOne::encode` with a limit at 101, outside its range \\[1, 100\\]");
        }

        TEST(CountWithinDeathTest, ACountOutsideItsRangeEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Exponent::encode(-512)),
                         "called `CountWithin::encode` with -512, outside its range \\[-511, 511\\]");
        }

        TEST(OnOffChooseAsCodeDeathTest, AValueThatIsNoChoiceEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(OnOffChooseAsCode::encode(static_cast<OnOffChoose>(5))),
                         "called `OnOffChooseAsCode::encode` with 5, which is no enumerator of its enum");
        }

        TEST(OnOffChooseAsCodeDeathTest, ACodeOfNoChoiceEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(OnOffChooseAsCode::decode(2)),
                         "called `OnOffChooseAsCode::decode` with 2, which is none of -1, 0 and 1");
        }

        TEST(SwitchAsCodeDeathTest, ANegativeCodeEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(SwitchAsCode::decode(-1)),
                         "called `SwitchAsCode::decode` with -1, which is below 0");
        }
#endif

    } // namespace
} // namespace hylix
