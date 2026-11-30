// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>

#include "gtest/gtest.h"

#include "hylix/solve/setting.h"
#include "hylix/solve/settings/tolerances.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(ToleranceSettings::kPrimalFeasibility), const Setting<double>>);
        static_assert(std::same_as<decltype(ToleranceSettings::kDualFeasibility), const Setting<double>>);
        static_assert(std::same_as<decltype(ToleranceSettings::kPrimalResidual), const Setting<double>>);
        static_assert(std::same_as<decltype(ToleranceSettings::kDualResidual), const Setting<double>>);
        static_assert(std::same_as<decltype(ToleranceSettings::kOptimality), const Setting<double>>);
        static_assert(std::same_as<decltype(ToleranceSettings::kKkt), const Setting<double>>);
        static_assert(std::same_as<decltype(ToleranceSettings::kIntegrality), const Setting<double>>);

        TEST(ToleranceSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(ToleranceSettings::kPrimalFeasibility.name(), "primal_feasibility_tolerance");
            EXPECT_EQ(ToleranceSettings::kDualFeasibility.name(), "dual_feasibility_tolerance");
            EXPECT_EQ(ToleranceSettings::kPrimalResidual.name(), "primal_residual_tolerance");
            EXPECT_EQ(ToleranceSettings::kDualResidual.name(), "dual_residual_tolerance");
            EXPECT_EQ(ToleranceSettings::kOptimality.name(), "optimality_tolerance");
            EXPECT_EQ(ToleranceSettings::kKkt.name(), "kkt_tolerance");
            EXPECT_EQ(ToleranceSettings::kIntegrality.name(), "mip_feasibility_tolerance");
        }

    } // namespace
} // namespace hylix
