// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/testing/bounded_wait.h"
#include "hylix/testing/process_threads.h"

namespace hylix::testing
{
    namespace
    {

        TEST(ProcessThreadsTest, TheCountHasTheCallingThread)
        {
            EXPECT_GE(process_thread_count(), 1);
        }

        TEST(ProcessThreadsTest, TheIdsAreAscendingAndHaveTheCallingThread)
        {
            const std::vector<std::uint64_t> ids = process_thread_ids();

            EXPECT_GE(ids.size(), 1);
            EXPECT_TRUE(std::ranges::is_sorted(ids));
        }

        TEST(ProcessThreadsTest, ASettledCountHasTheCallingThread)
        {
            EXPECT_GE(settled_process_thread_count(), 1);
        }

        // A thread that runs is in the count and has an id of its own, and once joined the count falls back. The thread
        // waits for its release for at most two seconds, and is released on every path.
        TEST(ProcessThreadsTest, AThreadThatRunsIsCountedAndOneThatWasJoinedIsNot)
        {
            const std::size_t before = settled_process_thread_count();
            std::atomic<bool> started = false;
            std::atomic<bool> released = false;
            std::size_t during = 0;
            std::vector<std::uint64_t> ids_before = process_thread_ids();
            std::vector<std::uint64_t> ids_during;
            {
                const std::jthread thread([&started, &released]
                {
                    started = true;
                    static_cast<void>(wait_until([&released]
                    {
                        return released.load();
                    }, std::chrono::milliseconds(2000)));
                });
                EXPECT_TRUE(wait_until([&started]
                {
                    return started.load();
                }, std::chrono::milliseconds(2000)));
                during = process_thread_count();
                ids_during = process_thread_ids();
                released = true;
            }

            EXPECT_GE(during, before + 1);
            // A thread the system started for the process meanwhile may be among them, and one that ended gone.
            std::erase_if(ids_before, [&ids_during](const std::uint64_t id)
            {
                return !std::ranges::binary_search(ids_during, id);
            });
            EXPECT_GT(ids_during.size(), ids_before.size());
            EXPECT_TRUE(process_thread_count_falls_to(before));
        }

    } // namespace
} // namespace hylix::testing
