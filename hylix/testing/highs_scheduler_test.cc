// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Each test runs on a thread of its own, which starts with no scheduler, and ends the one it makes.

#include <concepts>
#include <cstddef>
#include <thread>
#include <utility>

#include "gtest/gtest.h"

#include "hylix/testing/highs_scheduler.h"
#include "hylix/testing/process_threads.h"

namespace hylix::testing
{
    namespace
    {

        // Runs `body` on a thread of its own, which starts with no scheduler, and joins it.
        template<typename Body>
            requires(std::invocable<Body&>)
        void on_a_fresh_thread(Body body)
        {
            std::jthread thread(std::move(body));
            thread.join();
        }

        TEST(HighsSchedulerTest, AThreadWithNoSchedulerHasNoneOfAnySize)
        {
            on_a_fresh_thread([]
            {
                EXPECT_FALSE(has_scheduler_of(2));
                // The question made a scheduler of three threads.
                end_highs_scheduler();
            });
        }

        TEST(HighsSchedulerTest, AMadeSchedulerHasItsSizeAndNoOther)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(3));

                EXPECT_TRUE(has_scheduler_of(3));
                EXPECT_FALSE(has_scheduler_of(2));
                EXPECT_FALSE(has_scheduler_of(4));
                end_highs_scheduler();
            });
        }

        TEST(HighsSchedulerTest, ASchedulerMadeAsASolveMakesItIsKeptAgainstAnotherSize)
        {
            on_a_fresh_thread([]
            {
                EXPECT_TRUE(make_highs_scheduler(2));

                EXPECT_FALSE(make_highs_scheduler(3));
                EXPECT_TRUE(has_scheduler_of(2));
                end_highs_scheduler();
            });
        }

        TEST(HighsSchedulerTest, AnEndedSchedulerLeavesNoWorkerAndAnotherSizeMayBeMade)
        {
            on_a_fresh_thread([]
            {
                const std::size_t before = settled_process_thread_count();
                ASSERT_TRUE(make_highs_scheduler(3));

                end_highs_scheduler();

                EXPECT_TRUE(process_thread_count_falls_to(before));
                EXPECT_TRUE(make_highs_scheduler(2));
                EXPECT_TRUE(has_scheduler_of(2));
                end_highs_scheduler();
            });
        }

    } // namespace
} // namespace hylix::testing
