// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// HiGHS's scheduler of the calling thread, as a test reads, makes and ends it: `has_scheduler_of`,
/// `make_highs_scheduler` and `end_highs_scheduler`.
///
/// HiGHS's count of a scheduler's threads, `highs::parallel::num_threads`, stands in a header of its `parallel/`
/// folder, which no file of hylix includes. So a test reads the size through HiGHS's compiled
/// `Highs::initializeMultiThreading`, which keeps the scheduler a thread has and answers whether a solver's
/// `threads` agrees with its size. The header includes nothing of HiGHS; its compiled half, `highs_scheduler.cc`, is
/// built into the tests' own library, `hylix_testing`.
///
/// The file uses nothing of the library. The tests of the scheduler use it.

#ifndef HYLIX_TESTING_HIGHS_SCHEDULER_H_3AED09E9_6D2A_484E_86C0_1CFA293F2B0E
#define HYLIX_TESTING_HIGHS_SCHEDULER_H_3AED09E9_6D2A_484E_86C0_1CFA293F2B0E

#include <cstddef>

namespace hylix::testing
{
    /// Whether the calling thread has a scheduler of HiGHS of exactly `count` threads: HiGHS refuses a solver that
    /// asks for one thread more, which it does only where the thread has a scheduler of another size, and accepts
    /// one that asks for `count`. Where the thread has no scheduler, the first question makes one of `count + 1`
    /// threads, and the answer is `false`.
    ///
    /// @param count The count of threads, the owner included.
    /// @return `true` where the thread's scheduler has `count` threads.
    /// @pre `count` is at least 1 and below the largest `int`.
    [[nodiscard]] bool has_scheduler_of(std::size_t count);

    /// Makes the calling thread's scheduler as a solve makes it, through HiGHS's `initializeMultiThreading` on a
    /// solver whose `threads` is `count`: 0 for HiGHS's own count, the physical cores. Where the thread has a
    /// scheduler, it is kept.
    ///
    /// @param count The count of threads, the owner included; 0 for HiGHS's own.
    /// @return `true` where HiGHS accepted: the thread had no scheduler, or one of `count` threads, or `count` is 0.
    /// @pre `count` is below the largest `int`.
    [[nodiscard]] bool make_highs_scheduler(std::size_t count);

    /// Ends the calling thread's scheduler and joins its workers, through HiGHS's blocking `resetThreadScheduler`;
    /// where the thread has none, it does nothing. A scheduler the library made on the thread is ended so too, and is
    /// made again by the next run of a model there only where the model's count differs from the last one the library
    /// made.
    void end_highs_scheduler();
} // namespace hylix::testing

#endif // HYLIX_TESTING_HIGHS_SCHEDULER_H_3AED09E9_6D2A_484E_86C0_1CFA293F2B0E
