// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <filesystem>
#include <optional>

#include "gtest/gtest.h"

#include "hylix/solve/setting.h"
#include "hylix/solve/settings/log.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(LogSettings::kOutput), const Setting<bool>>);
        static_assert(std::same_as<decltype(LogSettings::kToConsole), const Setting<bool>>);
        static_assert(std::same_as<decltype(LogSettings::kFile), const Setting<std::optional<std::filesystem::path>>>);
        static_assert(std::same_as<decltype(LogSettings::kTimeless), const Setting<bool>>);
        static_assert(std::same_as<decltype(LogSettings::kGitHash), const Setting<bool>>);

        TEST(LogSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(LogSettings::kOutput.name(), "output_flag");
            EXPECT_EQ(LogSettings::kToConsole.name(), "log_to_console");
            EXPECT_EQ(LogSettings::kFile.name(), "log_file");
            EXPECT_EQ(LogSettings::kTimeless.name(), "timeless_log");
            EXPECT_EQ(LogSettings::kGitHash.name(), "log_githash");
        }

    } // namespace
} // namespace hylix
