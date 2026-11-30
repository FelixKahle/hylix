// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/settings/first_order.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(FirstOrderSettings::kIterationLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(FirstOrderSettings::kOptimalityTolerance), const Setting<double>>);
        static_assert(std::same_as<decltype(FirstOrderSettings::kScaling), const Setting<Flags<FirstOrderScaling>>>);
        static_assert(std::same_as<decltype(FirstOrderSettings::kRuizIterations), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(FirstOrderSettings::kRestart), const Setting<bool, SwitchAsCode>>);
        static_assert(std::same_as<decltype(FirstOrderSettings::kStepSize), const Setting<FirstOrderStepSize>>);

        TEST(FirstOrderSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(FirstOrderSettings::kIterationLimit.name(), "pdlp_iteration_limit");
            EXPECT_EQ(FirstOrderSettings::kOptimalityTolerance.name(), "pdlp_optimality_tolerance");
            EXPECT_EQ(FirstOrderSettings::kScaling.name(), "pdlp_scaling_mode");
            EXPECT_EQ(FirstOrderSettings::kRuizIterations.name(), "pdlp_ruiz_iterations");
            EXPECT_EQ(FirstOrderSettings::kRestart.name(), "pdlp_cupdlpc_restart_method");
            EXPECT_EQ(FirstOrderSettings::kStepSize.name(), "pdlp_step_size_strategy");
        }

        TEST(FirstOrderScalingTest, EachScalingIsTheBitOfHighsAndASetPrintsTheirNames)
        {
            EXPECT_EQ(static_cast<std::int32_t>(FirstOrderScaling::kRuiz), 1);
            EXPECT_EQ(static_cast<std::int32_t>(FirstOrderScaling::kL2), 2);
            EXPECT_EQ(static_cast<std::int32_t>(FirstOrderScaling::kPockChambolle), 4);
            EXPECT_EQ(
                absl::StrCat(Flags<FirstOrderScaling>{FirstOrderScaling::kPockChambolle, FirstOrderScaling::kRuiz}),
                "{ruiz, pock_chambolle}");
            EXPECT_EQ(std::format("{}", FirstOrderScaling::kL2), "l2");
        }

        TEST(FirstOrderStepSizeTest, EachStepSizeHasTheCodeOfHighsAndPrintsAsItsName)
        {
            std::ostringstream stream;
            stream << FirstOrderStepSize::kPid;

            EXPECT_EQ(static_cast<std::int32_t>(FirstOrderStepSize::kFixed), 0);
            EXPECT_EQ(static_cast<std::int32_t>(FirstOrderStepSize::kAdaptive), 1);
            EXPECT_EQ(static_cast<std::int32_t>(FirstOrderStepSize::kPid), 3);
            EXPECT_EQ(setting_codes(std::type_identity<FirstOrderStepSize>{}).size(), 3U);
            EXPECT_EQ(absl::StrCat(FirstOrderStepSize::kAdaptive), "adaptive");
            EXPECT_EQ(std::format("{:>6}", FirstOrderStepSize::kFixed), " fixed");
            EXPECT_EQ(stream.str(), "pid");
        }

    } // namespace
} // namespace hylix
