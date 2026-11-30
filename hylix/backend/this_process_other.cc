// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The calling process on a system that has no `getpid`, and no fork: one process is all the code ever runs in. The
// build compiles this file on such systems, and `this_process_posix.cc` elsewhere.

#include <cstdint>

#include "hylix/backend/this_process.h"

namespace hylix
{
    std::uint64_t this_process()
    {
        return 0;
    }
} // namespace hylix
