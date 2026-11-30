// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <format>
#include <sstream>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/events.h"

namespace hylix
{
    namespace
    {

        static_assert(std::is_aggregate_v<LogLine> && std::is_trivially_copyable_v<LogLine>);
        static_assert(std::is_invocable_r_v<void, LogHandler&, const LogLine&>);

        TEST(LogLevelTest, ALevelPrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << LogLevel::kWarning;

            EXPECT_EQ(absl::StrCat(LogLevel::kInfo), "info");
            EXPECT_EQ(absl::StrCat(LogLevel::kDetailed), "detailed");
            EXPECT_EQ(absl::StrCat(LogLevel::kVerbose), "verbose");
            EXPECT_EQ(std::format("{}", LogLevel::kError), "error");
            EXPECT_EQ(stream.str(), "warning");
        }

        TEST(LogHandlerTest, AHandlerKeepsWhatItCaptures)
        {
            std::string seen;
            LogHandler handler = [&seen](const LogLine& line)
            {
                seen = absl::StrCat(line.level, ": ", line.text);
            };

            handler(LogLine{
                .level = LogLevel::kInfo,
                .text = "Running HiGHS\n",
            });

            EXPECT_EQ(seen, "info: Running HiGHS\n");
        }

    } // namespace
} // namespace hylix
