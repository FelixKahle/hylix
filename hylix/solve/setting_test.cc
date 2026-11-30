// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <chrono>
#include <concepts>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codes.h"
#include "hylix/solve/setting_words.h"
#include "hylix/solve/settings/run.h"

namespace hylix
{
    namespace
    {

        constexpr double kInfinity = std::numeric_limits<double>::infinity();
        constexpr std::int32_t kLargestIndex = std::numeric_limits<std::int32_t>::max();

        // An enum HiGHS would know by integer codes.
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

        // An enum HiGHS would know as bits.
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

        static_assert(SettingValue<Pace> && SettingValue<Flags<Part>>);
        static_assert(CheckedCodec<SettingCodec<Pace>, Pace> && CheckedCodec<SettingCodec<Method>, Method>);
        static_assert(CheckedCodec<SettingCodec<Flags<Part>>, Flags<Part>>);
        static_assert(!CheckedCodec<SettingCodec<std::int32_t>, std::int32_t>);
        static_assert(std::same_as<SettingCodec<Pace>::Encoded, std::int32_t>);
        static_assert(std::same_as<SettingCodec<Flags<Part>>::Encoded, std::int32_t>);
        static_assert(!SettingArgument<std::int32_t, Pace> && !SettingArgument<Part, Flags<Part>>);
        static_assert(SettingArgument<Flags<Part>, Flags<Part>>);

        // A setting names its codec; by default the codec of its type.
        static_assert(std::same_as<Setting<bool>, Setting<bool, SettingCodec<bool>>>);
        static_assert(SettingCodecOf<SettingCodec<Limit<Seconds>>, Limit<Seconds>>);
        static_assert(!SettingCodecOf<SettingCodec<Limit<Seconds>>, Limit<double>>);
        static_assert(!SettingCodecOf<SettingCodec<bool>, std::int32_t>);

        static_assert(SettingValue<bool> && SettingValue<std::int32_t> && SettingValue<double>);
        static_assert(SettingValue<Seconds> && SettingValue<Limit<Seconds>> && SettingValue<Limit<std::int32_t>>);
        static_assert(SettingValue<Limit<double>> && SettingValue<std::optional<std::filesystem::path>>);
        static_assert(SettingValue<Method> && SettingValue<OnOffChoose>);
        static_assert(!SettingValue<std::string> && !SettingValue<float> && !SettingValue<std::int64_t>);
        static_assert(!SettingValue<std::filesystem::path> && !SettingValue<std::string_view>);

        // What `Model::set` takes for a setting of a type that is a number, an enum or a switch: that type alone.
        static_assert(!SettingArgument<const char*, bool> && !SettingArgument<const char (&)[6], bool>);
        static_assert(!SettingArgument<int, bool> && !SettingArgument<bool, std::int32_t>);
        static_assert(!SettingArgument<int, double> && !SettingArgument<double, std::int32_t>);
        static_assert(!SettingArgument<const char*, Method> && !SettingArgument<std::string, Method>);
        static_assert(!SettingArgument<OnOffChoose, Method> && !SettingArgument<double, Seconds>);
        // The forms 10.1 shows a user writing, each accepted.
        static_assert(SettingArgument<Limit<Seconds>, Limit<Seconds>>);
        static_assert(SettingArgument<Method, Method> && SettingArgument<const Method&, Method>);
        static_assert(SettingArgument<double, double> && SettingArgument<bool, bool>);
        static_assert(SettingArgument<int, std::int32_t>);
        // A class type takes what converts to it: a file takes a path, a text, or none.
        static_assert(SettingArgument<std::filesystem::path, std::optional<std::filesystem::path>>);
        static_assert(SettingArgument<const char (&)[10], std::optional<std::filesystem::path>>);
        static_assert(SettingArgument<std::nullopt_t, std::optional<std::filesystem::path>>);
        // A limit takes its value's own type, a duration `std::chrono` converts without loss, and `kNoLimit`.
        static_assert(SettingArgument<Seconds, Limit<Seconds>> &&
                      SettingArgument<std::chrono::seconds, Limit<Seconds>>);
        static_assert(SettingArgument<int, Limit<std::int32_t>> && SettingArgument<double, Limit<double>>);
        static_assert(SettingArgument<NoLimit, Limit<Seconds>> && SettingArgument<const NoLimit&, Limit<double>>);
        static_assert(!SettingArgument<double, Limit<Seconds>> && !SettingArgument<int, Limit<Seconds>>);
        static_assert(!SettingArgument<double, Limit<std::int32_t>> && !SettingArgument<bool, Limit<std::int32_t>>);
        static_assert(!SettingArgument<int, Limit<double>> && !SettingArgument<bool, Limit<double>>);

        // A setting is made by the library alone: from no text of a caller's.
        static_assert(!std::constructible_from<Setting<double>, std::string_view>);
        static_assert(!std::constructible_from<Setting<double>, const char*>);
        static_assert(std::copyable<Setting<double>>);

        // Each value travels as one of HiGHS's four kinds.
        static_assert(std::same_as<SettingCodec<bool>::Encoded, bool>);
        static_assert(std::same_as<SettingCodec<std::int32_t>::Encoded, std::int32_t>);
        static_assert(std::same_as<SettingCodec<double>::Encoded, double>);
        static_assert(std::same_as<SettingCodec<Seconds>::Encoded, double>);
        static_assert(std::same_as<SettingCodec<Limit<Seconds>>::Encoded, double>);
        static_assert(std::same_as<SettingCodec<Limit<std::int32_t>>::Encoded, std::int32_t>);
        static_assert(std::same_as<SettingCodec<Limit<double>>::Encoded, double>);
        static_assert(std::same_as<SettingCodec<std::optional<std::filesystem::path>>::Encoded, std::string>);
        static_assert(std::same_as<SettingCodec<Method>::Encoded, std::string>);

        TEST(SettingCodecTest, APlainValueTravelsAsItself)
        {
            EXPECT_EQ(SettingCodec<bool>::encode(true), true);
            EXPECT_EQ(SettingCodec<std::int32_t>::encode(7), 7);
            EXPECT_EQ(SettingCodec<double>::decode(0.25), 0.25);
            EXPECT_EQ(SettingCodec<Seconds>::encode(Seconds{1.5}), 1.5);
            EXPECT_EQ(SettingCodec<Seconds>::decode(2.0), Seconds{2.0});
        }

        TEST(SettingCodecTest, NoLimitTravelsAsTheInfinityOfItsKind)
        {
            EXPECT_EQ(SettingCodec<Limit<Seconds>>::encode(Limit<Seconds>::none()), kInfinity);
            EXPECT_EQ(SettingCodec<Limit<double>>::encode(Limit<double>::none()), kInfinity);
            EXPECT_EQ(SettingCodec<Limit<std::int32_t>>::encode(Limit<std::int32_t>::none()), kLargestIndex);
            EXPECT_EQ(SettingCodec<Limit<Seconds>>::decode(kInfinity), Limit<Seconds>::none());
            EXPECT_EQ(SettingCodec<Limit<std::int32_t>>::decode(kLargestIndex), Limit<std::int32_t>::none());
        }

        TEST(SettingCodecTest, ALimitAtAValueTravelsAsTheValue)
        {
            EXPECT_EQ(SettingCodec<Limit<Seconds>>::encode(Limit<Seconds>::at(Seconds{30.0})), 30.0);
            EXPECT_EQ(SettingCodec<Limit<std::int32_t>>::encode(Limit<std::int32_t>::at(0)), 0);
            EXPECT_EQ(SettingCodec<Limit<Seconds>>::decode(0.0), Limit<Seconds>::at(Seconds{0.0}));
            EXPECT_EQ(SettingCodec<Limit<std::int32_t>>::decode(12), Limit<std::int32_t>::at(12));
        }

        TEST(SettingCodecTest, NoFileTravelsAsTheEmptyName)
        {
            using Codec = SettingCodec<std::optional<std::filesystem::path>>;

            EXPECT_EQ(Codec::encode(std::nullopt), "");
            EXPECT_EQ(Codec::encode(std::filesystem::path("run/highs.log")), "run/highs.log");
            EXPECT_EQ(Codec::decode(""), std::nullopt);
            EXPECT_EQ(Codec::decode("highs.log"), std::filesystem::path("highs.log"));
        }

        TEST(SettingCodecTest, AnEnumTravelsAsItsWordOfHighs)
        {
            EXPECT_EQ(SettingCodec<Method>::encode(Method::kBarrier), "ipm");
            EXPECT_EQ(SettingCodec<Method>::decode("pdlp"), Method::kFirstOrder);
            EXPECT_EQ(SettingCodec<OnOffChoose>::encode(OnOffChoose::kOff), "off");
            EXPECT_EQ(SettingCodec<OnOffChoose>::decode("choose"), OnOffChoose::kChoose);
        }

        TEST(SettingCodecTest, EveryEnumeratorTravelsThereAndBack)
        {
            for (const SettingWord<Method>& entry : setting_words(std::type_identity<Method>{}))
            {
                EXPECT_EQ(SettingCodec<Method>::decode(SettingCodec<Method>::encode(entry.value)), entry.value)
                    << entry.word;
            }
            for (const SettingWord<OnOffChoose>& entry : setting_words(std::type_identity<OnOffChoose>{}))
            {
                EXPECT_EQ(SettingCodec<OnOffChoose>::decode(SettingCodec<OnOffChoose>::encode(entry.value)),
                          entry.value)
                    << entry.word;
            }
        }

        TEST(SettingCodecTest, AnEnumOfCodesTravelsAsItsCode)
        {
            EXPECT_EQ(SettingCodec<Pace>::encode(Pace::kChoose), -1);
            EXPECT_EQ(SettingCodec<Pace>::encode(Pace::kFast), 2);
            EXPECT_EQ(SettingCodec<Pace>::decode(0), Pace::kSlow);
            EXPECT_EQ(SettingCodec<Pace>::decode(2), Pace::kFast);
        }

        TEST(SettingCodecTest, ASetOfFlagsTravelsAsItsBits)
        {
            EXPECT_EQ(SettingCodec<Flags<Part>>::encode(Flags<Part>{}), 0);
            EXPECT_EQ(SettingCodec<Flags<Part>>::encode(Flags<Part>{Part::kFirst, Part::kThird}), 9);
            EXPECT_EQ(SettingCodec<Flags<Part>>::decode(0), Flags<Part>{});
            EXPECT_EQ(SettingCodec<Flags<Part>>::decode(10), (Flags<Part>{Part::kSecond, Part::kThird}));
        }

#if HYLIX_ASSERTIONS_ON
        TEST(SettingCodecDeathTest, ACodeOfNoEnumeratorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(SettingCodec<Pace>::decode(1)),
                         "called `SettingCodec::decode` with 1, which is the code of no enumerator of its enum");
        }

        TEST(SettingCodecDeathTest, AValueThatIsNoEnumeratorIsNotEncoded)
        {
            EXPECT_DEATH(static_cast<void>(SettingCodec<Pace>::encode(static_cast<Pace>(1))),
                         "called `SettingCodec::encode` with 1, which is no enumerator of its enum");
            EXPECT_DEATH(static_cast<void>(SettingCodec<Method>::encode(static_cast<Method>(9))),
                         "called `SettingCodec::encode` with 9, which is no enumerator of its enum");
        }

        TEST(SettingCodecDeathTest, ABitOfNoEnumeratorEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(SettingCodec<Flags<Part>>::decode(5)),
                         "called `SettingCodec::decode` with 5, which sets a bit of no enumerator of its enum");
        }
#endif

        TEST(SettingCodecTest, TheEnumCodecsAdmitTheEnumeratorsAlone)
        {
            EXPECT_TRUE(SettingCodec<Pace>::admits(Pace::kFast));
            EXPECT_FALSE(SettingCodec<Pace>::admits(static_cast<Pace>(1)));
            EXPECT_TRUE(SettingCodec<Method>::admits(Method::kSimplex));
            EXPECT_FALSE(SettingCodec<Method>::admits(static_cast<Method>(9)));
            EXPECT_TRUE(SettingCodec<Flags<Part>>::admits(Flags<Part>{Part::kFirst, Part::kThird}));
        }

        TEST(SettingTest, ASettingNamesItsOptionOfHighsAndPrintsAsTheName)
        {
            std::ostringstream stream;
            stream << RunSettings::kTimeLimit;

            EXPECT_EQ(RunSettings::kTimeLimit.name(), "time_limit");
            EXPECT_EQ(absl::StrCat(RunSettings::kMethod), "solver");
            EXPECT_EQ(std::format("{}", RunSettings::kRandomSeed), "random_seed");
            EXPECT_EQ(std::format("{:>12}", RunSettings::kRandomSeed), " random_seed");
            EXPECT_EQ(stream.str(), "time_limit");
        }

    } // namespace
} // namespace hylix
