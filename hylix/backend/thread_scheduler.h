// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The scheduler of HiGHS on the solving thread, made to fit a run before it starts: `fit_thread_scheduler`, and
/// where HiGHS has the last word, `thread_scheduler_refuses` and `refit_thread_scheduler`.
///
/// HiGHS keeps one scheduler of threads per thread that solves, made at a size that then stays, and fails a run whose
/// option `threads` asks for another size. Before a run of a model that sets a count, the backend makes the calling
/// thread's scheduler that count; before one that sets none it asks for nothing, and HiGHS keeps what the thread has
/// or makes one of its own choice. When a thread on which the library made or used a scheduler ends, the scheduler is
/// ended: its workers are joined before the thread's end completes where the system lets a thread that ends wait for
/// another, and are told to finish, ending after the thread, on Windows, where it does not. What the thread has is
/// kept in a word of the thread's own, written here alone: a hint, since a program that drives HiGHS's scheduler
/// itself between two runs can leave it stale, and HiGHS has the last word.
///
/// The functions are defined in `thread_scheduler.cc`, which asks HiGHS. The header includes nothing of HiGHS, but it
/// is no interface: only the backend's and the model's compiled files include it.

#ifndef HYLIX_BACKEND_THREAD_SCHEDULER_H_89BE1498_3755_4CA7_B6CF_3B6A6A9D9964
#define HYLIX_BACKEND_THREAD_SCHEDULER_H_89BE1498_3755_4CA7_B6CF_3B6A6A9D9964

#include <cstdint>

namespace hylix
{
    /// Makes the calling thread's scheduler of HiGHS the one a run whose option `threads` is `threads` asks for, as far
    /// as the thread's word tells.
    ///
    /// For a count: where the backend last made the thread's scheduler of that count, it costs a comparison; otherwise
    /// the scheduler the thread has, whoever made it, is ended and its workers joined, and one of the count is made
    /// through HiGHS's compiled `initializeMultiThreading`. For 0, HiGHS's own choice, it asks for nothing: the first
    /// time on a thread it makes the request a run of HiGHS makes, which keeps a scheduler the thread has and makes
    /// one of HiGHS's choice where it has none; after that it costs a comparison. From the first call on a thread, the
    /// scheduler is ended when the thread ends, and its workers joined where the system lets a thread that ends wait
    /// for another.
    ///
    /// @param threads HiGHS's option `threads` of the run about to start: 0 for HiGHS's own choice, or a count.
    /// @pre `threads >= 0`.
    /// @pre The calling thread is not running a handler of a run, the only code of the library that runs on a thread
    ///     while HiGHS runs there.
    void fit_thread_scheduler(std::int32_t threads);

    /// Whether HiGHS refuses a run whose option `threads` is `threads` on the calling thread for the size of its
    /// scheduler: asked of HiGHS with the request a run makes, `initializeMultiThreading` on a solver of no model,
    /// which refuses a count that differs from the size of the scheduler the thread has. One solver made and asked.
    ///
    /// @param threads HiGHS's option `threads`: 0 for HiGHS's own choice, which is never refused, or a count.
    /// @return `true` where a run of `threads` would be refused for the scheduler's size.
    /// @pre `threads >= 0`.
    /// @pre The calling thread is not running a handler of a run.
    [[nodiscard]] bool thread_scheduler_refuses(std::int32_t threads);

    /// Makes the calling thread's scheduler of HiGHS one of `threads` threads, whatever the thread's word says: the
    /// scheduler the thread has is ended and its workers joined, and one of the count is made. For a run refused for
    /// the scheduler's size where the word said it fits.
    ///
    /// @param threads The count of threads, at least 1.
    /// @pre `threads >= 1`.
    /// @pre The calling thread is not running a handler of a run.
    void refit_thread_scheduler(std::int32_t threads);
} // namespace hylix

#endif // HYLIX_BACKEND_THREAD_SCHEDULER_H_89BE1498_3755_4CA7_B6CF_3B6A6A9D9964
