// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Whether a thread that is ending can join another, on Windows: it cannot. The destructors of a thread's objects of
// thread storage run from the system's notice that the thread is detaching, under the loader lock; every thread
// takes that lock to end, so a thread joined from there never ends, and the join never returns. The build compiles
// this file on Windows, and `thread_end_posix.cc` on POSIX systems.

#include "hylix/backend/thread_end.h"

namespace hylix
{
    bool is_join_possible_at_thread_end()
    {
        return false;
    }
} // namespace hylix
