// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A wait that ends by its own bound: `wait_until`.
///
/// A test that waits for another thread, or for the system, to do something must end even where that never
/// happens. `wait_until` asks a condition once a millisecond, at most as many times as its bound has milliseconds,
/// and answers whether it came to hold.
///
/// The file uses nothing of the library. The tests that wait use it.

#ifndef HYLIX_TESTING_BOUNDED_WAIT_H_D924F97C_AD20_4ECB_A091_9E342FFB373B
#define HYLIX_TESTING_BOUNDED_WAIT_H_D924F97C_AD20_4ECB_A091_9E342FFB373B

#include <chrono>
#include <concepts>
#include <thread>

namespace hylix::testing
{
    /// Waits until `holds` answers `true`, for at most `bound`: it asks at once, and again after each of at most
    /// `bound` waits of a millisecond.
    ///
    /// @tparam Condition The type of the condition.
    /// @param holds The condition, asked on the calling thread.
    /// @param bound The longest wait.
    /// @return Whether the condition held at its last asking.
    template<typename Condition>
        requires(std::predicate<Condition&>)
    [[nodiscard]] bool wait_until(Condition holds, const std::chrono::milliseconds bound)
    {
        for (std::chrono::milliseconds waited{0}; waited < bound; ++waited)
        {
            if (holds())
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return holds();
    }
} // namespace hylix::testing

#endif // HYLIX_TESTING_BOUNDED_WAIT_H_D924F97C_AD20_4ECB_A091_9E342FFB373B
