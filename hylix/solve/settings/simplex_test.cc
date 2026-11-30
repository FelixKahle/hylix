// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstdint>
#include <format>
#include <sstream>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/limit.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/settings/simplex.h"

namespace hylix
{
    namespace
    {

        static_assert(std::same_as<decltype(SimplexSettings::kStrategy), const Setting<SimplexStrategy>>);
        static_assert(std::same_as<decltype(SimplexSettings::kScaling), const Setting<SimplexScaling>>);
        static_assert(std::same_as<decltype(SimplexSettings::kDualEdgeWeight), const Setting<EdgeWeight>>);
        static_assert(std::same_as<decltype(SimplexSettings::kPrimalEdgeWeight), const Setting<EdgeWeight>>);
        static_assert(std::same_as<decltype(SimplexSettings::kIterationLimit), const Setting<Limit<std::int32_t>>>);
        static_assert(std::same_as<decltype(SimplexSettings::kUpdateLimit), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(SimplexSettings::kMinConcurrency), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(SimplexSettings::kMaxConcurrency), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(SimplexSettings::kDualize), const Setting<OnOffChoose, OnOffChooseAsCode>>);
        static_assert(std::same_as<decltype(SimplexSettings::kPermute), const Setting<OnOffChoose, OnOffChooseAsCode>>);
        static_assert(std::same_as<decltype(SimplexSettings::kPricing), const Setting<SimplexPricing>>);
        static_assert(
            std::same_as<decltype(SimplexSettings::kUnscaledSolution), const Setting<SimplexUnscaledSolution>>);
        static_assert(std::same_as<decltype(SimplexSettings::kMatrixScaleExponentLimit), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(SimplexSettings::kDualCleanupLevelLimit), const Setting<std::int32_t>>);
        static_assert(
            std::same_as<decltype(SimplexSettings::kDualPhase1CleanupLevelLimit), const Setting<std::int32_t>>);
        static_assert(std::same_as<decltype(SimplexSettings::kAvoidUnnecessaryRefactor), const Setting<bool>>);
        static_assert(std::same_as<decltype(SimplexSettings::kRefactorErrorTolerance), const Setting<double>>);
        static_assert(std::same_as<decltype(SimplexSettings::kDevexSwitchErrorThreshold), const Setting<double>>);
        static_assert(std::same_as<decltype(SimplexSettings::kDualCostPerturbation), const Setting<double>>);
        static_assert(std::same_as<decltype(SimplexSettings::kPrimalBoundPerturbation), const Setting<double>>);
        static_assert(std::same_as<decltype(SimplexSettings::kDualPivotGrowthTolerance), const Setting<double>>);
        static_assert(std::same_as<decltype(SimplexSettings::kFactorPivotThreshold), const Setting<double>>);
        static_assert(std::same_as<decltype(SimplexSettings::kFactorPivotTolerance), const Setting<double>>);
        static_assert(
            std::same_as<decltype(SimplexSettings::kCheckLessInfeasibleDualSteepestEdge), const Setting<bool>>);
        static_assert(std::same_as<decltype(SimplexSettings::kUseLessInfeasibleDualSteepestEdge), const Setting<bool>>);

        TEST(SimplexSettingsTest, EachSettingNamesItsOptionOfHighs)
        {
            EXPECT_EQ(SimplexSettings::kStrategy.name(), "simplex_strategy");
            EXPECT_EQ(SimplexSettings::kScaling.name(), "simplex_scale_strategy");
            EXPECT_EQ(SimplexSettings::kDualEdgeWeight.name(), "simplex_dual_edge_weight_strategy");
            EXPECT_EQ(SimplexSettings::kPrimalEdgeWeight.name(), "simplex_primal_edge_weight_strategy");
            EXPECT_EQ(SimplexSettings::kIterationLimit.name(), "simplex_iteration_limit");
            EXPECT_EQ(SimplexSettings::kUpdateLimit.name(), "simplex_update_limit");
            EXPECT_EQ(SimplexSettings::kMinConcurrency.name(), "simplex_min_concurrency");
            EXPECT_EQ(SimplexSettings::kMaxConcurrency.name(), "simplex_max_concurrency");
            EXPECT_EQ(SimplexSettings::kDualize.name(), "simplex_dualize_strategy");
            EXPECT_EQ(SimplexSettings::kPermute.name(), "simplex_permute_strategy");
            EXPECT_EQ(SimplexSettings::kPricing.name(), "simplex_price_strategy");
            EXPECT_EQ(SimplexSettings::kUnscaledSolution.name(), "simplex_unscaled_solution_strategy");
            EXPECT_EQ(SimplexSettings::kMatrixScaleExponentLimit.name(), "allowed_matrix_scale_factor");
            EXPECT_EQ(SimplexSettings::kDualCleanupLevelLimit.name(), "max_dual_simplex_cleanup_level");
            EXPECT_EQ(SimplexSettings::kDualPhase1CleanupLevelLimit.name(), "max_dual_simplex_phase1_cleanup_level");
            EXPECT_EQ(SimplexSettings::kAvoidUnnecessaryRefactor.name(), "no_unnecessary_rebuild_refactor");
            EXPECT_EQ(SimplexSettings::kRefactorErrorTolerance.name(), "rebuild_refactor_solution_error_tolerance");
            EXPECT_EQ(SimplexSettings::kDevexSwitchErrorThreshold.name(),
                      "dual_steepest_edge_weight_log_error_threshold");
            EXPECT_EQ(SimplexSettings::kDualCostPerturbation.name(), "dual_simplex_cost_perturbation_multiplier");
            EXPECT_EQ(SimplexSettings::kPrimalBoundPerturbation.name(), "primal_simplex_bound_perturbation_multiplier");
            EXPECT_EQ(SimplexSettings::kDualPivotGrowthTolerance.name(), "dual_simplex_pivot_growth_tolerance");
            EXPECT_EQ(SimplexSettings::kFactorPivotThreshold.name(), "factor_pivot_threshold");
            EXPECT_EQ(SimplexSettings::kFactorPivotTolerance.name(), "factor_pivot_tolerance");
            EXPECT_EQ(SimplexSettings::kCheckLessInfeasibleDualSteepestEdge.name(), "less_infeasible_DSE_check");
            EXPECT_EQ(SimplexSettings::kUseLessInfeasibleDualSteepestEdge.name(), "less_infeasible_DSE_choose_row");
        }

        TEST(SimplexEnumsTest, EachEnumeratorHasTheCodeOfHighs)
        {
            EXPECT_EQ(static_cast<std::int32_t>(SimplexStrategy::kChoose), 0);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexStrategy::kDual), 1);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexStrategy::kDualParallelSingleIteration), 2);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexStrategy::kDualParallelMultipleIterations), 3);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexStrategy::kPrimal), 4);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexScaling::kOff), 0);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexScaling::kChoose), 1);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexScaling::kEquilibration), 2);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexScaling::kForcedEquilibration), 3);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexScaling::kMaxValue), 4);
            EXPECT_EQ(static_cast<std::int32_t>(EdgeWeight::kChoose), -1);
            EXPECT_EQ(static_cast<std::int32_t>(EdgeWeight::kDantzig), 0);
            EXPECT_EQ(static_cast<std::int32_t>(EdgeWeight::kDevex), 1);
            EXPECT_EQ(static_cast<std::int32_t>(EdgeWeight::kSteepestEdge), 2);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexPricing::kColumn), 0);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexPricing::kRow), 1);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexPricing::kRowSwitch), 2);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexPricing::kRowSwitchColumnSwitch), 3);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexUnscaledSolution::kNone), 0);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexUnscaledSolution::kRefine), 1);
            EXPECT_EQ(static_cast<std::int32_t>(SimplexUnscaledSolution::kDirect), 2);
        }

        TEST(SimplexEnumsTest, EachEnumeratorPrintsAsItsNameThroughEachWay)
        {
            std::ostringstream stream;
            stream << EdgeWeight::kSteepestEdge;

            EXPECT_EQ(absl::StrCat(SimplexStrategy::kDualParallelMultipleIterations),
                      "dual_parallel_multiple_iterations");
            EXPECT_EQ(absl::StrCat(SimplexScaling::kForcedEquilibration), "forced_equilibration");
            EXPECT_EQ(std::format("{}", SimplexPricing::kRowSwitchColumnSwitch), "row_switch_column_switch");
            EXPECT_EQ(std::format("{:>7}", SimplexUnscaledSolution::kRefine), " refine");
            EXPECT_EQ(stream.str(), "steepest_edge");
        }

    } // namespace
} // namespace hylix
