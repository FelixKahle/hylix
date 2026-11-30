// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <limits>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/testing/highs_scheduler.h"

namespace hylix::testing
{
    namespace
    {
        // What HiGHS answers a solver of no model, quiet, whose `threads` is `count`, asking for the thread's
        // scheduler.
        HighsStatus ask_for_scheduler(const std::size_t count)
        {
            // Checks, not `DCHECK`s: the test library runs in every build.
            CHECK(count < static_cast<std::size_t>(std::numeric_limits<HighsInt>::max()))
                << "a scheduler of " << count << " threads is more than HiGHS counts";
            Highs asker;
            CHECK(asker.setOptionValue("output_flag", false) == HighsStatus::kOk);
            // Exact: below the largest `HighsInt`, by the check above.
            CHECK(asker.setOptionValue("threads", static_cast<HighsInt>(count)) == HighsStatus::kOk);
            return asker.initializeMultiThreading();
        }
    } // namespace

    bool has_scheduler_of(const std::size_t count)
    {
        CHECK(count >= 1) << "a scheduler has at least 1 thread";

        // Asked first, so that a thread with no scheduler is not given one of `count` by the question itself.
        if (ask_for_scheduler(count + 1) != HighsStatus::kError)
        {
            return false;
        }
        return ask_for_scheduler(count) == HighsStatus::kOk;
    }

    bool make_highs_scheduler(const std::size_t count)
    {
        return ask_for_scheduler(count) == HighsStatus::kOk;
    }

    void end_highs_scheduler()
    {
        Highs::resetThreadScheduler(true);
    }
} // namespace hylix::testing
