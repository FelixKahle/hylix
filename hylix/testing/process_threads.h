// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// How many threads the process has: `process_thread_count`, the system's own count, and two checks of it that end
/// by a bound: `settled_process_thread_count`, which waits for threads that ended to leave the count, and
/// `process_thread_count_falls_to`, which waits for the count to come down to a value. And which threads it has:
/// `process_thread_ids`, the system's own id of each.
///
/// A scheduler of HiGHS starts threads of its own and, where it is ended by a blocking reset, joins them. A test of
/// that reads the count of the process's threads: asked of the kernel on macOS (`process_threads_apple.cc`) and
/// read from `/proc/self/status` on Linux (`process_threads_linux.cc`), and counted in a snapshot of the system's
/// threads on Windows (`process_threads_windows.cc`); the build compiles the one of its system. A test that a
/// scheduler was kept, not ended and made again, reads the ids of the threads: the kernel's id of each thread on
/// macOS, which it never gives twice, the directory `/proc/self/task` on Linux, and the snapshot on Windows. A
/// joined thread may stay in the system's count for a moment after its join returns, and the system may start a
/// thread of its own at any time, so a test holds a count to one side only, and waits a bounded time for it.
///
/// The file uses `bounded_wait.h` of the test library. The tests of the scheduler use it.

#ifndef HYLIX_TESTING_PROCESS_THREADS_H_83F1DBC3_B6AF_47F8_A430_110AC718958B
#define HYLIX_TESTING_PROCESS_THREADS_H_83F1DBC3_B6AF_47F8_A430_110AC718958B

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "hylix/testing/bounded_wait.h"

namespace hylix::testing
{
    /// The number of threads the process has now, as the system counts them.
    ///
    /// @return The count, at least 1.
    [[nodiscard]] std::size_t process_thread_count();

    /// The system's id of each thread the process has now, in ascending order. A thread that ended may keep its
    /// place for a moment after its join returns, so a test holds that ids are kept, never that one is gone.
    ///
    /// @return The ids, at least one.
    [[nodiscard]] std::vector<std::uint64_t> process_thread_ids();

    /// The number of threads the process has once threads that ended before the call have left the system's count:
    /// read once a millisecond until 25 readings in a row agree, for at most two seconds.
    ///
    /// @return The last reading, at least 1.
    [[nodiscard]] inline std::size_t settled_process_thread_count()
    {
        constexpr int kAgreeing = 25;
        std::size_t last = process_thread_count();
        int agreeing = 1;
        static_cast<void>(wait_until([&last, &agreeing]
        {
            const std::size_t count = process_thread_count();
            agreeing = count == last ? agreeing + 1 : 1;
            last = count;
            return agreeing >= kAgreeing;
        }, std::chrono::milliseconds(2000)));
        return last;
    }

    /// Whether the count of the process's threads comes down to at most `most` within two seconds.
    ///
    /// @param most The count waited for, or less.
    /// @return `true` where a reading gave at most `most`.
    [[nodiscard]] inline bool process_thread_count_falls_to(const std::size_t most)
    {
        return wait_until([most]
        {
            return process_thread_count() <= most;
        }, std::chrono::milliseconds(2000));
    }
} // namespace hylix::testing

#endif // HYLIX_TESTING_PROCESS_THREADS_H_83F1DBC3_B6AF_47F8_A430_110AC718958B
