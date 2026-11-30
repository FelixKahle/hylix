// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <format>
#include <set>
#include <sstream>
#include <string_view>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/setting_codes.h"
#include "hylix/solve/settings/presolve.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(PresolveSettings::kMode), const Setting<PresolveMode>>);
        static_assert(std::same_as<decltype(PresolveSettings::kReductionLimit),
                                   const Setting<Limit<std::int32_t>, LimitNoneAsMinusOne<0, 2147483646>>>);
        static_assert(std::same_as<decltype(PresolveSettings::kRestartReductionLimit),
                                   const Setting<Limit<std::int32_t>, LimitNoneAsMinusOne<1, 1073741823>>>);
        static_assert(std::same_as<decltype(PresolveSettings::kRulesOff), const Setting<Flags<PresolveRule>>>);
        static_assert(std::same_as<decltype(PresolveSettings::kSubstitutionFillIn), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(PresolveSettings::kPivotThreshold), const Setting<double>>);
        static_assert(std::same_as<decltype(PresolveSettings::kFourierMotzkinObjective), const Setting<bool>>);

        TEST(PresolveSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(PresolveSettings::kMode.name(), "presolve_mode");
            EXPECT_EQ(PresolveSettings::kReductionLimit.name(), "presolve_reduction_limit");
            EXPECT_EQ(PresolveSettings::kRestartReductionLimit.name(), "restart_presolve_reduction_limit");
            EXPECT_EQ(PresolveSettings::kRulesOff.name(), "presolve_rule_off");
            EXPECT_EQ(PresolveSettings::kSubstitutionFillIn.name(), "presolve_substitution_maxfillin");
            EXPECT_EQ(PresolveSettings::kPivotThreshold.name(), "presolve_pivot_threshold");
            EXPECT_EQ(PresolveSettings::kFourierMotzkinObjective.name(), "presolve_fm_obj_reformulation");
        }

        TEST(PresolveModeTest, EachModeHasTheCodeOfHighsAndPrintsAsItsName)
        {
            std::ostringstream stream;
            stream << PresolveMode::kFull;

            EXPECT_EQ(static_cast<std::int32_t>(PresolveMode::kChoose), 0);
            EXPECT_EQ(static_cast<std::int32_t>(PresolveMode::kInitialSweep), 1);
            EXPECT_EQ(static_cast<std::int32_t>(PresolveMode::kLight), 2);
            EXPECT_EQ(static_cast<std::int32_t>(PresolveMode::kFull), 3);
            EXPECT_EQ(absl::StrCat(PresolveMode::kInitialSweep), "initial_sweep");
            EXPECT_EQ(std::format("{:>6}", PresolveMode::kLight), " light");
            EXPECT_EQ(stream.str(), "full");
        }

        TEST(PresolveRuleTest, TheRulesAreTheTwentyFourBitsOfHighsInItsOrder)
        {
            std::set<std::string_view> names;
            std::int32_t next_bit = 1;
            for (const SettingCode<PresolveRule>& entry : setting_codes(std::type_identity<PresolveRule>{}))
            {
                EXPECT_EQ(static_cast<std::int32_t>(entry.value), next_bit) << entry.name;
                names.insert(entry.name);
                next_bit *= 2;
            }

            EXPECT_EQ(names.size(), 24U);
            EXPECT_EQ(static_cast<std::int32_t>(PresolveRule::kEmptyRow), 1);
            EXPECT_EQ(static_cast<std::int32_t>(PresolveRule::kProbing), 1 << 15);
            EXPECT_EQ(static_cast<std::int32_t>(PresolveRule::kWeaklyDominatedColumn), 1 << 23);
        }

        TEST(PresolveRuleTest, ASetOfRulesPrintsTheirNames)
        {
            EXPECT_EQ(absl::StrCat(Flags<PresolveRule>{PresolveRule::kProbing, PresolveRule::kSparsify}),
                      "{sparsify, probing}");
            EXPECT_EQ(std::format("{}", PresolveRule::kDualFixing), "dual_fixing");
        }

    } // namespace
} // namespace hylix
