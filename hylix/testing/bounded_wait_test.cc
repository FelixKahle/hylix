// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <atomic>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"

#include "hylix/testing/bounded_wait.h"

namespace hylix::testing
{
    namespace
    {

        TEST(BoundedWaitTest, AConditionThatHoldsEndsTheWaitAtOnce)
        {
            int asked = 0;

            EXPECT_TRUE(wait_until([&asked]
            {
                ++asked;
                return true;
            }, std::chrono::milliseconds(1000)));

            EXPECT_EQ(asked, 1);
        }

        TEST(BoundedWaitTest, AConditionThatNeverHoldsEndsTheWaitAtItsBound)
        {
            int asked = 0;

            EXPECT_FALSE(wait_until([&asked]
            {
                ++asked;
                return false;
            }, std::chrono::milliseconds(5)));

            EXPECT_EQ(asked, 6);
        }

        TEST(BoundedWaitTest, AConditionAnotherThreadMakesTrueIsSeen)
        {
            std::atomic<bool> done = false;
            const std::jthread setter([&done]
            {
                done = true;
            });

            EXPECT_TRUE(wait_until([&done]
            {
                return done.load();
            }, std::chrono::milliseconds(2000)));
        }

    } // namespace
} // namespace hylix::testing
