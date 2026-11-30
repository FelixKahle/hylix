// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/settings/barrier.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(BarrierSettings::kOptimalityTolerance), const Setting<double>>);
        static_assert(std::same_as<decltype(BarrierSettings::kIterationLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(BarrierSettings::kCrossoverStartTolerance), const Setting<double>>);
        static_assert(std::same_as<decltype(BarrierSettings::kDualization), const Setting<BarrierDualization>>);
        static_assert(std::same_as<decltype(BarrierSettings::kCentring), const Setting<bool>>);
        static_assert(std::same_as<decltype(BarrierSettings::kCentringStepLimit), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(BarrierSettings::kCentringRatioTolerance), const Setting<double>>);

        TEST(BarrierSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(BarrierSettings::kOptimalityTolerance.name(), "ipm_optimality_tolerance");
            EXPECT_EQ(BarrierSettings::kIterationLimit.name(), "ipm_iteration_limit");
            EXPECT_EQ(BarrierSettings::kCrossoverStartTolerance.name(), "start_crossover_tolerance");
            EXPECT_EQ(BarrierSettings::kDualization.name(), "ipx_dualize_strategy");
            EXPECT_EQ(BarrierSettings::kCentring.name(), "run_centring");
            EXPECT_EQ(BarrierSettings::kCentringStepLimit.name(), "max_centring_steps");
            EXPECT_EQ(BarrierSettings::kCentringRatioTolerance.name(), "centring_ratio_tolerance");
        }

        TEST(BarrierDualizationTest, EachEnumeratorHasTheCodeOfHighsAndPrintsAsItsName)
        {
            std::ostringstream stream;
            stream << BarrierDualization::kByShape;

            EXPECT_EQ(static_cast<std::int32_t>(BarrierDualization::kOff), -1);
            EXPECT_EQ(static_cast<std::int32_t>(BarrierDualization::kByShape), 2);
            EXPECT_EQ(setting_codes(std::type_identity<BarrierDualization>{}).size(), 2U);
            EXPECT_EQ(absl::StrCat(BarrierDualization::kOff), "off");
            EXPECT_EQ(std::format("{:>4}", BarrierDualization::kOff), " off");
            EXPECT_EQ(stream.str(), "by_shape");
        }

        // `BarrierDualization{}` is code 0, no enumerator, and needs no cast.
        TEST(BarrierDualizationTest, AValueThatIsNoEnumeratorPrintsAsItsNumber)
        {
            // The value of no enumerator is what is tested.
            const BarrierDualization no_dualization{}; // NOLINT(bugprone-invalid-enum-default-initialization)
            EXPECT_EQ(absl::StrCat(no_dualization), "0");
            EXPECT_EQ(std::format("{}", static_cast<BarrierDualization>(3)), "3");
        }

    } // namespace
} // namespace hylix
