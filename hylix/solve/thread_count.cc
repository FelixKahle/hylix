// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <cstddef>

#include "hylix/solve/thread_count.h"

// HiGHS's count of the physical cores, compiled in HiGHS. It is declared here as `highs/parallel/HighsParallel.h`
// declares it, and that header is not included: the scheduler's code in it throws and catches, and this file is
// compiled without exceptions. A change of its signature in a later HiGHS would still link; the test
// `ThreadSchedulerTest.AModelThatLeavesTheCountSolvesOnHighsOwnChoiceThePhysicalCores` guards it, holding HiGHS's
// own count to `physical_cores`.
namespace highs::parallel
{
    unsigned int available_core_count();
} // namespace highs::parallel

namespace hylix
{
    ThreadCount ThreadCount::physical_cores()
    {
        // HiGHS answers half the hardware threads where it cannot read the cores, which is 0 where the standard
        // library cannot tell the hardware threads either; a run has at least one thread.
        const std::size_t cores = std::max(std::size_t{1}, std::size_t{highs::parallel::available_core_count()});
        return ThreadCount::of(std::min(cores, kMost));
    }
} // namespace hylix
