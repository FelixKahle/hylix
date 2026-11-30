// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <format>
#include <limits>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/thread_count.h"

namespace hylix
{
    namespace
    {

        static_assert(std::is_trivially_copyable_v<ThreadCount>);
        static_assert(!std::is_constructible_v<ThreadCount, std::size_t>);
        static_assert(!std::is_convertible_v<std::size_t, ThreadCount>);

        TEST(ThreadCountTest, AThreadCountOfACountIsThatCount)
        {
            EXPECT_EQ(ThreadCount::of(8).count(), 8);
            EXPECT_EQ(ThreadCount::of(1).count(), 1);
        }

        TEST(ThreadCountTest, OneIsOneThread)
        {
            EXPECT_EQ(ThreadCount::one().count(), 1);
            EXPECT_EQ(ThreadCount::one(), ThreadCount::of(1));
        }

        TEST(ThreadCountTest, ThePhysicalCoresAreAtLeastOneThread)
        {
            EXPECT_GE(ThreadCount::physical_cores().count(), 1);
            EXPECT_EQ(ThreadCount::physical_cores(), ThreadCount::physical_cores());
        }

        TEST(ThreadCountTest, TwoCountsAreEqualWhereTheirCountsAre)
        {
            EXPECT_EQ(ThreadCount::of(3), ThreadCount::of(3));
            EXPECT_NE(ThreadCount::of(3), ThreadCount::of(4));
        }

        TEST(ThreadCountTest, ACountPrintsAsItsThreadsThroughEachWay)
        {
            std::ostringstream stream;
            stream << ThreadCount::of(8);

            EXPECT_EQ(absl::StrCat(ThreadCount::of(8)), "8 threads");
            EXPECT_EQ(absl::StrCat(ThreadCount::one()), "1 thread");
            EXPECT_EQ(std::format("{}", ThreadCount::of(2)), "2 threads");
            EXPECT_EQ(std::format("{:>10}", ThreadCount::of(2)), " 2 threads");
            EXPECT_EQ(stream.str(), "8 threads");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(ThreadCountDeathTest, ACountOfNoThreadEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(ThreadCount::of(0)), "called `ThreadCount::of` with 0 threads");
        }

        TEST(ThreadCountDeathTest, ACountPastTheLargestIntEndsTheProgram)
        {
            const auto past = static_cast<std::size_t>(std::numeric_limits<int>::max()) + 1;

            EXPECT_DEATH(static_cast<void>(ThreadCount::of(past)),
                         "called `ThreadCount::of` with 2147483648 threads, more than 2147483647");
        }
#endif

    } // namespace
} // namespace hylix
