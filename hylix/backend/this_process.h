// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Which process the calling code runs in: `this_process`.
///
/// A forked child holds its parent's memory, the thread storage of the thread that forked among it, but none of the
/// parent's other threads. The object that ends a thread's scheduler of HiGHS remembers the process it was made in
/// and does nothing in another. The function is defined in a compiled file the build picks per platform:
/// `this_process_posix.cc` asks `getpid` where the system has it, and `this_process_other.cc` answers a constant
/// where it has not, as there is no fork there.
///
/// The file uses nothing of the library. `thread_scheduler.cc` uses it.

#ifndef HYLIX_BACKEND_THIS_PROCESS_H_FE857C1D_8C65_42EC_A06D_8B703AF62396
#define HYLIX_BACKEND_THIS_PROCESS_H_FE857C1D_8C65_42EC_A06D_8B703AF62396

#include <cstdint>

namespace hylix
{
    /// The calling process, as the system tells it apart from the others it runs: two calls in one process give one
    /// value, and a forked child gives another than its parent.
    ///
    /// @return The identity of the calling process.
    [[nodiscard]] std::uint64_t this_process();
} // namespace hylix

#endif // HYLIX_BACKEND_THIS_PROCESS_H_FE857C1D_8C65_42EC_A06D_8B703AF62396
