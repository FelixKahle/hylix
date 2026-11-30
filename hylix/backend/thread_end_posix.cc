// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Whether a thread that is ending can join another, on a POSIX system: it can. The destructors of a thread's objects
// of thread storage run on the thread before it ends, holding no lock of the system, so a thread they join ends on
// its own. The build compiles this file on such systems, and `thread_end_windows.cc` on Windows.

#include "hylix/backend/thread_end.h"

namespace hylix
{
    bool is_join_possible_at_thread_end()
    {
        return true;
    }
} // namespace hylix
