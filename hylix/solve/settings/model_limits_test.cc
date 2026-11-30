// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>

#include "gtest/gtest.h"

#include "hylix/solve/setting.h"
#include "hylix/solve/settings/model_limits.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(ModelLimitSettings::kInfiniteCost), const Setting<double>>);
        static_assert(std::same_as<decltype(ModelLimitSettings::kInfiniteBound), const Setting<double>>);
        static_assert(std::same_as<decltype(ModelLimitSettings::kSmallMatrixValue), const Setting<double>>);
        static_assert(std::same_as<decltype(ModelLimitSettings::kLargeMatrixValue), const Setting<double>>);

        TEST(ModelLimitSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(ModelLimitSettings::kInfiniteCost.name(), "infinite_cost");
            EXPECT_EQ(ModelLimitSettings::kInfiniteBound.name(), "infinite_bound");
            EXPECT_EQ(ModelLimitSettings::kSmallMatrixValue.name(), "small_matrix_value");
            EXPECT_EQ(ModelLimitSettings::kLargeMatrixValue.name(), "large_matrix_value");
        }

    } // namespace
} // namespace hylix
