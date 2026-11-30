// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <optional>

#include "gtest/gtest.h"

#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/thread_count.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(RunSettings::kTimeLimit), const Setting<Limit<Seconds>>>);
        static_assert(std::same_as<decltype(RunSettings::kThreads), const Setting<std::optional<ThreadCount>>>);
        static_assert(std::same_as<decltype(RunSettings::kRandomSeed), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(RunSettings::kMethod), const Setting<Method>>);
        static_assert(std::same_as<decltype(RunSettings::kPresolve), const Setting<OnOffChoose>>);
        static_assert(std::same_as<decltype(RunSettings::kParallel), const Setting<OnOffChoose>>);
        static_assert(std::same_as<decltype(RunSettings::kCrossover), const Setting<OnOffChoose>>);
        static_assert(std::same_as<decltype(RunSettings::kSolveRelaxation), const Setting<bool>>);
        static_assert(std::same_as<decltype(RunSettings::kUseWarmStart), const Setting<bool>>);
        static_assert(std::same_as<decltype(RunSettings::kObjectiveBound), const Setting<Limit<double>>>);
        static_assert(std::same_as<decltype(RunSettings::kObjectiveTarget),
                                   const Setting<Limit<double>, LimitNoneAsNegativeInfinity>>);
        static_assert(std::same_as<decltype(RunSettings::kAllowInfeasibleOrUnbounded), const Setting<bool>>);
        static_assert(std::same_as<decltype(RunSettings::kObjectiveScaleExponent),
                                   const Setting<std::int32_t, CountWithin<-511, 511>>>);
        static_assert(std::same_as<decltype(RunSettings::kBoundScaleExponent),
                                   const Setting<std::int32_t, CountWithin<-511, 511>>>);

        TEST(RunSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(RunSettings::kTimeLimit.name(), "time_limit");
            EXPECT_EQ(RunSettings::kThreads.name(), "threads");
            EXPECT_EQ(RunSettings::kRandomSeed.name(), "random_seed");
            EXPECT_EQ(RunSettings::kMethod.name(), "solver");
            EXPECT_EQ(RunSettings::kPresolve.name(), "presolve");
            EXPECT_EQ(RunSettings::kParallel.name(), "parallel");
            EXPECT_EQ(RunSettings::kCrossover.name(), "run_crossover");
            EXPECT_EQ(RunSettings::kSolveRelaxation.name(), "solve_relaxation");
            EXPECT_EQ(RunSettings::kUseWarmStart.name(), "use_warm_start");
            EXPECT_EQ(RunSettings::kObjectiveBound.name(), "objective_bound");
            EXPECT_EQ(RunSettings::kObjectiveTarget.name(), "objective_target");
            EXPECT_EQ(RunSettings::kAllowInfeasibleOrUnbounded.name(), "allow_unbounded_or_infeasible");
            EXPECT_EQ(RunSettings::kObjectiveScaleExponent.name(), "user_objective_scale");
            EXPECT_EQ(RunSettings::kBoundScaleExponent.name(), "user_bound_scale");
        }

    } // namespace
} // namespace hylix
