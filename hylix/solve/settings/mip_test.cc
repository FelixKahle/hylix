// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_words.h"
#include "hylix/solve/settings/mip.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(MipSettings::kNodeLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(MipSettings::kStallNodeLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(MipSettings::kStartNodeLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(MipSettings::kLeafLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(MipSettings::kImprovingSolutionLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(MipSettings::kRelativeGap), const Setting<double>>);
        static_assert(std::same_as<decltype(MipSettings::kAbsoluteGap), const Setting<double>>);
        static_assert(std::same_as<decltype(MipSettings::kHeuristicEffort), const Setting<double>>);
        static_assert(std::same_as<decltype(MipSettings::kRunFeasibilityJump), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kRunRins), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kRunRens), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kRunRootReducedCost), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kRunZiRound), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kRunShifting), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kDetectSymmetry), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kAllowRestart), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kRootPresolveOnly), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kAllowCutSeparationAtNodes), const Setting<bool>>);
        static_assert(std::same_as<decltype(MipSettings::kProbingLifting), const Setting<ProbingLifting>>);
        static_assert(std::same_as<decltype(MipSettings::kRelaxationCutAgeLimit), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(MipSettings::kCutPoolAgeLimit), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(MipSettings::kCutPoolSoftLimit), const Setting<std::int32_t>>);
        static_assert(
            std::same_as<decltype(MipSettings::kPseudoCostReliableObservations), const Setting<std::int32_t>>);
        static_assert(
            std::same_as<decltype(MipSettings::kMinCliqueEntriesForParallelism), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(MipSettings::kMinLoggingInterval), const Setting<Seconds>>);
        static_assert(std::same_as<decltype(MipSettings::kRelaxationMethod), const Setting<RelaxationMethod>>);

        TEST(MipSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(MipSettings::kNodeLimit.name(), "mip_max_nodes");
            EXPECT_EQ(MipSettings::kStallNodeLimit.name(), "mip_max_stall_nodes");
            EXPECT_EQ(MipSettings::kStartNodeLimit.name(), "mip_max_start_nodes");
            EXPECT_EQ(MipSettings::kLeafLimit.name(), "mip_max_leaves");
            EXPECT_EQ(MipSettings::kImprovingSolutionLimit.name(), "mip_max_improving_sols");
            EXPECT_EQ(MipSettings::kRelativeGap.name(), "mip_rel_gap");
            EXPECT_EQ(MipSettings::kAbsoluteGap.name(), "mip_abs_gap");
            EXPECT_EQ(MipSettings::kHeuristicEffort.name(), "mip_heuristic_effort");
            EXPECT_EQ(MipSettings::kRunFeasibilityJump.name(), "mip_heuristic_run_feasibility_jump");
            EXPECT_EQ(MipSettings::kRunRins.name(), "mip_heuristic_run_rins");
            EXPECT_EQ(MipSettings::kRunRens.name(), "mip_heuristic_run_rens");
            EXPECT_EQ(MipSettings::kRunRootReducedCost.name(), "mip_heuristic_run_root_reduced_cost");
            EXPECT_EQ(MipSettings::kRunZiRound.name(), "mip_heuristic_run_zi_round");
            EXPECT_EQ(MipSettings::kRunShifting.name(), "mip_heuristic_run_shifting");
            EXPECT_EQ(MipSettings::kDetectSymmetry.name(), "mip_detect_symmetry");
            EXPECT_EQ(MipSettings::kAllowRestart.name(), "mip_allow_restart");
            EXPECT_EQ(MipSettings::kRootPresolveOnly.name(), "mip_root_presolve_only");
            EXPECT_EQ(MipSettings::kAllowCutSeparationAtNodes.name(), "mip_allow_cut_separation_at_nodes");
            EXPECT_EQ(MipSettings::kProbingLifting.name(), "mip_lifting_for_probing");
            EXPECT_EQ(MipSettings::kRelaxationCutAgeLimit.name(), "mip_lp_age_limit");
            EXPECT_EQ(MipSettings::kCutPoolAgeLimit.name(), "mip_pool_age_limit");
            EXPECT_EQ(MipSettings::kCutPoolSoftLimit.name(), "mip_pool_soft_limit");
            EXPECT_EQ(MipSettings::kPseudoCostReliableObservations.name(), "mip_pscost_minreliable");
            EXPECT_EQ(MipSettings::kMinCliqueEntriesForParallelism.name(),
                      "mip_min_cliquetable_entries_for_parallelism");
            EXPECT_EQ(MipSettings::kMinLoggingInterval.name(), "mip_min_logging_interval");
            EXPECT_EQ(MipSettings::kRelaxationMethod.name(), "mip_lp_solver");
        }

        TEST(RelaxationMethodTest, EachMethodHasTheWordOfHighs)
        {
            EXPECT_EQ(word_of(RelaxationMethod::kChoose), "choose");
            EXPECT_EQ(word_of(RelaxationMethod::kSimplex), "simplex");
            EXPECT_EQ(word_of(RelaxationMethod::kBarrier), "ipm");
            EXPECT_EQ(word_of(RelaxationMethod::kBarrierIpx), "ipx");
            EXPECT_EQ(setting_words(std::type_identity<RelaxationMethod>{}).size(), std::size_t{4});
        }

        TEST(RelaxationMethodTest, AMethodPrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << RelaxationMethod::kBarrier;

            EXPECT_EQ(absl::StrCat(RelaxationMethod::kSimplex), "simplex");
            EXPECT_EQ(std::format("{:>4}", RelaxationMethod::kBarrierIpx), " ipx");
            EXPECT_EQ(stream.str(), "ipm");
        }

        TEST(ProbingLiftingTest, EachChoiceHasTheCodeOfHighsAndPrintsAsItsName)
        {
            std::ostringstream stream;
            stream << ProbingLifting::kWithFillIn;

            EXPECT_EQ(static_cast<std::int32_t>(ProbingLifting::kOff), -1);
            EXPECT_EQ(static_cast<std::int32_t>(ProbingLifting::kWithoutFillIn), 0);
            EXPECT_EQ(static_cast<std::int32_t>(ProbingLifting::kWithFillIn), 1);
            EXPECT_EQ(absl::StrCat(ProbingLifting::kOff), "off");
            EXPECT_EQ(std::format("{}", ProbingLifting::kWithoutFillIn), "without_fill_in");
            EXPECT_EQ(stream.str(), "with_fill_in");
        }

    } // namespace
} // namespace hylix
