// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The calling process on a system that has `getpid`, where a process may fork. The build compiles this file on such
// systems, and `this_process_other.cc` elsewhere.

#include <cstdint>
#include <unistd.h>

#include "hylix/backend/this_process.h"

namespace hylix
{
    std::uint64_t this_process()
    {
        // Exact: a process id is not negative.
        return static_cast<std::uint64_t>(getpid());
    }
} // namespace hylix
