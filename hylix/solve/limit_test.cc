// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <optional>
#include <sstream>
#include <type_traits>

#include "absl/hash/hash.h"
#include "absl/hash/hash_testing.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/limit.h"

namespace hylix
{
    namespace
    {

        static_assert(std::is_same_v<Seconds, std::chrono::duration<double>>);
        static_assert(std::is_trivially_copyable_v<Limit<Seconds>> && std::is_trivially_copyable_v<Limit<double>>);
        static_assert(LimitValue<Seconds> && LimitValue<double> && LimitValue<std::int32_t>);
        static_assert(!LimitValue<std::int64_t> && !LimitValue<float> && !LimitValue<bool>);
        // A limit converts from its value's own type and from `kNoLimit`, and from nothing else: a number of another
        // type, a `bool`, or a count for a duration does not compile.
        static_assert(std::is_convertible_v<double, Limit<double>> &&
                      std::is_convertible_v<std::int32_t, Limit<std::int32_t>>);
        static_assert(std::is_convertible_v<Seconds, Limit<Seconds>> &&
                      std::is_convertible_v<std::chrono::seconds, Limit<Seconds>> &&
                      std::is_convertible_v<std::chrono::milliseconds, Limit<Seconds>> &&
                      std::is_convertible_v<std::chrono::minutes, Limit<Seconds>>);
        static_assert(std::is_convertible_v<NoLimit, Limit<Seconds>> && std::is_convertible_v<NoLimit, Limit<double>> &&
                      std::is_convertible_v<NoLimit, Limit<std::int32_t>>);
        static_assert(!std::is_constructible_v<Limit<std::int32_t>, double> &&
                      !std::is_constructible_v<Limit<std::int32_t>, bool> &&
                      !std::is_constructible_v<Limit<std::int32_t>, std::int64_t> &&
                      !std::is_constructible_v<Limit<std::int32_t>, std::size_t> &&
                      !std::is_constructible_v<Limit<std::int32_t>, Seconds>);
        static_assert(!std::is_constructible_v<Limit<double>, int> && !std::is_constructible_v<Limit<double>, float> &&
                      !std::is_constructible_v<Limit<double>, bool> &&
                      !std::is_constructible_v<Limit<double>, Seconds>);
        static_assert(!std::is_constructible_v<Limit<Seconds>, double> &&
                      !std::is_constructible_v<Limit<Seconds>, int> && !std::is_constructible_v<Limit<Seconds>, bool>);
        static_assert(!std::is_constructible_v<Limit<double>, const char*>);
        // No limit is named, never made from an empty brace.
        static_assert(!std::is_convertible_v<std::nullopt_t, Limit<double>>);
        static_assert(!std::default_initializable<Limit<double>>);

        TEST(LimitTest, ALimitWrittenAsItsValueIsTheLimitAtIt)
        {
            const Limit<std::int32_t> nodes = 1000;
            const Limit<double> bound = -2.5;
            const Limit<Seconds> minute = std::chrono::seconds{60};
            const Limit<Seconds> moment = std::chrono::milliseconds{1500};
            const Limit<Seconds> half = Seconds{0.5};

            EXPECT_EQ(nodes, Limit<std::int32_t>::at(1000));
            EXPECT_EQ(bound, Limit<double>::at(-2.5));
            EXPECT_EQ(minute, Limit<Seconds>::at(Seconds{60.0}));
            EXPECT_EQ(moment, Limit<Seconds>::at(Seconds{1.5}));
            EXPECT_EQ(half, Limit<Seconds>::at(Seconds{0.5}));
        }

        TEST(LimitTest, NoLimitIsNoneOfEachKind)
        {
            const Limit<std::int32_t> nodes = kNoLimit;
            const Limit<double> bound = kNoLimit;
            const Limit<Seconds> time = kNoLimit;

            EXPECT_EQ(nodes, Limit<std::int32_t>::none());
            EXPECT_EQ(bound, Limit<double>::none());
            EXPECT_EQ(time, Limit<Seconds>::none());
        }

        TEST(LimitTest, NoneHasNoValue)
        {
            EXPECT_EQ(Limit<Seconds>::none().value(), std::nullopt);
            EXPECT_EQ(Limit<std::int32_t>::none().value(), std::nullopt);
            EXPECT_TRUE(Limit<double>::none().is_none());
        }

        TEST(LimitTest, ALimitAtAValueHasThatValue)
        {
            EXPECT_EQ(Limit<Seconds>::at(Seconds{30.0}).value(), Seconds{30.0});
            EXPECT_EQ(Limit<std::int32_t>::at(1000).value(), 1000);
            EXPECT_EQ(Limit<double>::at(-2.5).value(), -2.5);
            EXPECT_FALSE(Limit<double>::at(0.0).is_none());
        }

        TEST(LimitTest, TwoLimitsAreEqualWhereBothAreNoneOrAtOneValue)
        {
            EXPECT_EQ(Limit<double>::none(), Limit<double>::none());
            EXPECT_EQ(Limit<double>::at(1.0), Limit<double>::at(1.0));
            EXPECT_NE(Limit<double>::at(1.0), Limit<double>::at(2.0));
            EXPECT_NE(Limit<double>::at(1.0), Limit<double>::none());
        }

        TEST(LimitTest, LimitsHashByWhetherTheyAreNoneAndByTheirValue)
        {
            EXPECT_TRUE(absl::VerifyTypeImplementsAbslHashCorrectly({
                Limit<Seconds>::none(),
                Limit<Seconds>::at(Seconds{0.0}),
                Limit<Seconds>::at(Seconds{30.0}),
            }));
            EXPECT_TRUE(absl::VerifyTypeImplementsAbslHashCorrectly({
                Limit<std::int32_t>::none(),
                Limit<std::int32_t>::at(0),
                Limit<std::int32_t>::at(7),
            }));
            EXPECT_TRUE(absl::VerifyTypeImplementsAbslHashCorrectly({
                Limit<double>::none(),
                Limit<double>::at(-2.5),
                Limit<double>::at(1e30),
            }));
            EXPECT_EQ(std::hash<Limit<std::int32_t>>{}(Limit<std::int32_t>::at(7)),
                      absl::Hash<Limit<std::int32_t>>{}(Limit<std::int32_t>::at(7)));
        }

        TEST(LimitTest, ALimitPrintsAsItsValueOrAsNoLimitThroughEachWay)
        {
            std::ostringstream stream;
            stream << Limit<Seconds>::at(Seconds{30.0});

            EXPECT_EQ(absl::StrCat(Limit<Seconds>::at(Seconds{30.0})), "at most 30 seconds");
            EXPECT_EQ(absl::StrCat(Limit<Seconds>::at(Seconds{0.5})), "at most 0.5 seconds");
            EXPECT_EQ(absl::StrCat(Limit<std::int32_t>::at(1000)), "at most 1000");
            EXPECT_EQ(absl::StrCat(Limit<double>::at(0.1)), "at most 0.1");
            EXPECT_EQ(absl::StrCat(Limit<double>::none()), "no limit");
            EXPECT_EQ(std::format("{}", Limit<std::int32_t>::none()), "no limit");
            EXPECT_EQ(std::format("{:>9}", Limit<std::int32_t>::none()), " no limit");
            EXPECT_EQ(stream.str(), "at most 30 seconds");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(LimitDeathTest, ALimitAtTheInfinityItStandsForEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Limit<Seconds>::at(Seconds{std::numeric_limits<double>::infinity()})),
                         "called `Limit::at` with inf, the value that means no limit");
            EXPECT_DEATH(static_cast<void>(Limit<std::int32_t>::at(std::numeric_limits<std::int32_t>::max())),
                         "called `Limit::at` with 2147483647, the value that means no limit");
            EXPECT_DEATH(static_cast<void>(Limit<double>::at(-std::numeric_limits<double>::infinity())),
                         "called `Limit::at` with -inf, which is not finite");
        }

        TEST(LimitDeathTest, ALimitWrittenAsTheInfinityItStandsForEndsTheProgram)
        {
            EXPECT_DEATH({ [[maybe_unused]] const Limit<double> bound = std::numeric_limits<double>::infinity(); },
                         "called `Limit::Limit` with inf, the value that means no limit");
            EXPECT_DEATH(
                { [[maybe_unused]] const Limit<std::int32_t> nodes = std::numeric_limits<std::int32_t>::max(); },
                "called `Limit::Limit` with 2147483647, the value that means no limit");
        }

        TEST(LimitDeathTest, ALimitAtNanEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Limit<double>::at(std::numeric_limits<double>::quiet_NaN())),
                         "called `Limit::at` with nan, which is not finite");
        }
#endif

    } // namespace
} // namespace hylix
