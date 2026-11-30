// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Whether a thread that is ending can wait for another thread to end: `is_join_possible_at_thread_end`.
///
/// The object that ends a thread's scheduler of HiGHS does so from its destructor, an object of thread storage
/// destroyed as its thread ends, and joins the scheduler's workers there where the system lets it. The function is
/// defined in a compiled file the build picks per platform: `thread_end_posix.cc` where a thread ends as any code
/// runs, and `thread_end_windows.cc` on Windows, where it does not.
///
/// The file uses nothing of the library. `thread_scheduler.cc` uses it.

#ifndef HYLIX_BACKEND_THREAD_END_H_AFC876AB_70DC_4DD2_8174_E5559DBC30BA
#define HYLIX_BACKEND_THREAD_END_H_AFC876AB_70DC_4DD2_8174_E5559DBC30BA

namespace hylix
{
    /// Whether the destructor of an object of thread storage, run as its thread ends, can join another thread: one
    /// answer per system, the same for every call.
    ///
    /// @return `true` where a thread that is ending can wait for another to end.
    [[nodiscard]] bool is_join_possible_at_thread_end();
} // namespace hylix

#endif // HYLIX_BACKEND_THREAD_END_H_AFC876AB_70DC_4DD2_8174_E5559DBC30BA
