// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The settings of a model: its typed `set`, `get` and `reset_settings`, each a call of HiGHS's options by the key a
// `Setting` holds. The range a value must lie within is read from HiGHS's own record, inside the check that uses
// it, so that it is written in one place, HiGHS's, and a release build never reads it.
//
// An enum a setting takes as an integer of HiGHS has HiGHS's codes as the values of its enumerators; this file, the
// one where the settings meet HiGHS, holds each to HiGHS's own constant at compile time.

#include <cmath>
#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/simplex/SimplexConst.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/highs_status.h"
#include "hylix/model/model.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/settings/barrier.h"
#include "hylix/solve/settings/first_order.h"
#include "hylix/solve/settings/iis.h"
#include "hylix/solve/settings/presolve.h"
#include "hylix/solve/settings/simplex.h"

namespace hylix
{
    namespace
    {
        // Whether `value` has the integer `code` of HiGHS.
        template<typename E>
            requires(std::is_enum_v<E> && std::same_as<std::underlying_type_t<E>, std::int32_t>)
        constexpr bool has_code(const E value, const HighsInt code)
        {
            return static_cast<std::int32_t>(value) == code;
        }

        static_assert(has_code(SimplexStrategy::kChoose, kSimplexStrategyChoose));
        static_assert(has_code(SimplexStrategy::kDual, kSimplexStrategyDual));
        static_assert(has_code(SimplexStrategy::kDualParallelSingleIteration, kSimplexStrategyDualTasks));
        static_assert(has_code(SimplexStrategy::kDualParallelMultipleIterations, kSimplexStrategyDualMulti));
        static_assert(has_code(SimplexStrategy::kPrimal, kSimplexStrategyPrimal));
        static_assert(has_code(SimplexScaling::kOff, kSimplexScaleStrategyOff));
        static_assert(has_code(SimplexScaling::kChoose, kSimplexScaleStrategyChoose));
        static_assert(has_code(SimplexScaling::kEquilibration, kSimplexScaleStrategyEquilibration));
        static_assert(has_code(SimplexScaling::kForcedEquilibration, kSimplexScaleStrategyForcedEquilibration));
        static_assert(has_code(SimplexScaling::kMaxValue, kSimplexScaleStrategyMaxValue));
        static_assert(has_code(EdgeWeight::kChoose, kSimplexEdgeWeightStrategyChoose));
        static_assert(has_code(EdgeWeight::kDantzig, kSimplexEdgeWeightStrategyDantzig));
        static_assert(has_code(EdgeWeight::kDevex, kSimplexEdgeWeightStrategyDevex));
        static_assert(has_code(EdgeWeight::kSteepestEdge, kSimplexEdgeWeightStrategySteepestEdge));
        static_assert(has_code(SimplexPricing::kColumn, kSimplexPriceStrategyCol));
        static_assert(has_code(SimplexPricing::kRow, kSimplexPriceStrategyRow));
        static_assert(has_code(SimplexPricing::kRowSwitch, kSimplexPriceStrategyRowSwitch));
        static_assert(has_code(SimplexPricing::kRowSwitchColumnSwitch, kSimplexPriceStrategyRowSwitchColSwitch));
        static_assert(has_code(SimplexUnscaledSolution::kNone, kSimplexUnscaledSolutionStrategyNone));
        static_assert(has_code(SimplexUnscaledSolution::kRefine, kSimplexUnscaledSolutionStrategyRefine));
        static_assert(has_code(SimplexUnscaledSolution::kDirect, kSimplexUnscaledSolutionStrategyDirect));
        static_assert(OnOffChooseAsCode::encode(OnOffChoose::kOff) == kHighsOptionOff);
        static_assert(OnOffChooseAsCode::encode(OnOffChoose::kChoose) == kHighsOptionChoose);
        static_assert(OnOffChooseAsCode::encode(OnOffChoose::kOn) == kHighsOptionOn);
        static_assert(has_code(BarrierDualization::kOff, kIpxDualizeStrategyOff));
        static_assert(has_code(BarrierDualization::kByShape, kIpxDualizeStrategyLukas));
        static_assert(has_code(FirstOrderScaling::kRuiz, kPdlpScalingRuiz));
        static_assert(has_code(FirstOrderScaling::kL2, kPdlpScalingL2));
        static_assert(has_code(FirstOrderScaling::kPockChambolle, kPdlpScalingPC));
        static_assert(has_code(FirstOrderStepSize::kFixed, kPdlpStepSizeStrategyFixed));
        static_assert(has_code(FirstOrderStepSize::kAdaptive, kPdlpStepSizeStrategyAdaptive));
        static_assert(has_code(FirstOrderStepSize::kPid, kPdlpStepSizeStrategyPid));
        static_assert(has_code(PresolveMode::kChoose, kPresolveModeDefault));
        static_assert(has_code(PresolveMode::kInitialSweep, kPresolveModeInitialSweep));
        static_assert(has_code(PresolveMode::kLight, kPresolveModeLight));
        static_assert(has_code(PresolveMode::kFull, kPresolveModeFull));
        static_assert(has_code(IisStrategy::kFromLp, kIisStrategyFromLp));
        static_assert(has_code(IisStrategy::kIrreducible, kIisStrategyIrreducible));
        static_assert(has_code(IisStrategy::kColumnPriority, kIisStrategyColPriority));
        static_assert(has_code(IisStrategy::kRelaxation, kIisStrategyRelaxation));
        static_assert(has_code(PresolveRule::kEmptyRow, 1 << kPresolveRuleEmptyRow));
        static_assert(has_code(PresolveRule::kSingletonRow, 1 << kPresolveRuleSingletonRow));
        static_assert(has_code(PresolveRule::kRedundantRow, 1 << kPresolveRuleRedundantRow));
        static_assert(has_code(PresolveRule::kEmptyColumn, 1 << kPresolveRuleEmptyCol));
        static_assert(has_code(PresolveRule::kFixedColumn, 1 << kPresolveRuleFixedCol));
        static_assert(has_code(PresolveRule::kDominatedColumn, 1 << kPresolveRuleDominatedCol));
        static_assert(has_code(PresolveRule::kForcingRow, 1 << kPresolveRuleForcingRow));
        static_assert(has_code(PresolveRule::kForcingColumn, 1 << kPresolveRuleForcingCol));
        static_assert(has_code(PresolveRule::kFreeColumnSubstitution, 1 << kPresolveRuleFreeColSubstitution));
        static_assert(has_code(PresolveRule::kDoubletonEquation, 1 << kPresolveRuleDoubletonEquation));
        static_assert(has_code(PresolveRule::kDependentEquations, 1 << kPresolveRuleDependentEquations));
        static_assert(has_code(PresolveRule::kDependentFreeColumns, 1 << kPresolveRuleDependentFreeCols));
        static_assert(has_code(PresolveRule::kAggregator, 1 << kPresolveRuleAggregator));
        static_assert(has_code(PresolveRule::kParallelRowsAndColumns, 1 << kPresolveRuleParallelRowsAndCols));
        static_assert(has_code(PresolveRule::kSparsify, 1 << kPresolveRuleSparsify));
        static_assert(has_code(PresolveRule::kProbing, 1 << kPresolveRuleProbing));
        static_assert(has_code(PresolveRule::kEnumeration, 1 << kPresolveRuleEnumeration));
        static_assert(has_code(PresolveRule::kDualFixing, 1 << kPresolveRuleDualFixing));
        static_assert(has_code(PresolveRule::kZeroCostSingleton, 1 << kPresolveRuleZeroCostSingleton));
        static_assert(has_code(PresolveRule::kColumnStuffing, 1 << kPresolveRuleColStuffing));
        static_assert(has_code(PresolveRule::kDualFixProbing, 1 << kPresolveRuleDualFixProbing));
        static_assert(has_code(PresolveRule::kInitialSweep, 1 << kPresolveRuleInitialSweep));
        static_assert(has_code(PresolveRule::kFourierMotzkin, 1 << kPresolveRuleFourierMotzkin));
        static_assert(has_code(PresolveRule::kWeaklyDominatedColumn, 1 << kPresolveRuleWeaklyDominatedCol));
        // Every rule HiGHS has is an enumerator.
        static_assert(kPresolveRuleCount == 24);

        // The least and the greatest value of a record of HiGHS.
        template<typename N>
            requires(std::same_as<N, std::int32_t> || std::same_as<N, double>)
        struct RecordRange
        {
            // The least value the record takes.
            N least;
            // The greatest value the record takes.
            N greatest;

            // Whether `value` lies within the range; a NaN lies within none.
            [[nodiscard]] bool holds(const N value) const
            {
                return least <= value && value <= greatest;
            }
        };

        // The range of the integer record `key`.
        RecordRange<std::int32_t> int_range(const Highs& highs, const std::string& key)
        {
            HighsInt least = 0;
            HighsInt greatest = 0;
            [[maybe_unused]] const HighsStatus status = highs.getIntOptionValues(key, nullptr, &least, &greatest);
            DCHECK(is_answered(status)) << "highs should hold the option `" << key << "` as an integer";

            return RecordRange<std::int32_t>{
                .least = least,
                .greatest = greatest,
            };
        }

        // The range of the `double` record `key`.
        RecordRange<double> double_range(const Highs& highs, const std::string& key)
        {
            double least = 0.0;
            double greatest = 0.0;
            [[maybe_unused]] const HighsStatus status = highs.getDoubleOptionValues(key, nullptr, &least, &greatest);
            DCHECK(is_answered(status)) << "highs should hold the option `" << key << "` as a double";

            return RecordRange<double>{
                .least = least,
                .greatest = greatest,
            };
        }
    } // namespace

    void Model::set_option(const std::string_view key, const bool value)
    {
        Highs& highs = backend().highs();

        check_edit_accepted(highs.setOptionValue(std::string(key), value));
    }

    void Model::set_option(const std::string_view key, const std::int32_t value)
    {
        Highs& highs = backend().highs();
        const std::string name(key);
        DCHECK(int_range(highs, name).holds(value))
            << "called `Model::set` with " << value << " for `" << key << "`, outside its range ["
            << int_range(highs, name).least << ", " << int_range(highs, name).greatest << "]";

        check_edit_accepted(highs.setOptionValue(name, HighsInt{value}));
    }

    void Model::set_option(const std::string_view key, const double value)
    {
        Highs& highs = backend().highs();
        const std::string name(key);
        DCHECK(!std::isnan(value)) << "called `Model::set` with nan for `" << key << "`";
        DCHECK(double_range(highs, name).holds(value))
            << "called `Model::set` with " << value << " for `" << key << "`, outside its range ["
            << double_range(highs, name).least << ", " << double_range(highs, name).greatest << "]";

        check_edit_accepted(highs.setOptionValue(name, value));
    }

    void Model::set_option(const std::string_view key, const std::string& value)
    {
        Highs& highs = backend().highs();

        check_edit_accepted(highs.setOptionValue(std::string(key), value));
    }

    bool Model::bool_option(const std::string_view key) const
    {
        const Highs& highs = backend().highs();

        bool value = false;
        [[maybe_unused]] const HighsStatus status = highs.getBoolOptionValues(std::string(key), &value);
        DCHECK(is_answered(status)) << "highs should hold the option `" << key << "` as a bool";
        return value;
    }

    std::int32_t Model::int_option(const std::string_view key) const
    {
        const Highs& highs = backend().highs();

        HighsInt value = 0;
        [[maybe_unused]] const HighsStatus status = highs.getIntOptionValues(std::string(key), &value);
        DCHECK(is_answered(status)) << "highs should hold the option `" << key << "` as an integer";
        return value;
    }

    double Model::double_option(const std::string_view key) const
    {
        const Highs& highs = backend().highs();

        double value = 0.0;
        [[maybe_unused]] const HighsStatus status = highs.getDoubleOptionValues(std::string(key), &value);
        DCHECK(is_answered(status)) << "highs should hold the option `" << key << "` as a double";
        return value;
    }

    std::string Model::string_option(const std::string_view key) const
    {
        const Highs& highs = backend().highs();

        std::string value;
        [[maybe_unused]] const HighsStatus status = highs.getStringOptionValues(std::string(key), &value);
        DCHECK(is_answered(status)) << "highs should hold the option `" << key << "` as a string";
        return value;
    }

    void Model::reset_settings()
    {
        Highs& highs = backend().highs();

        // HiGHS's reset gives `log_file` its default and leaves the file open, so that the log would still reach a
        // file no setting names; the empty name closes it first.
        check_edit_accepted(highs.setOptionValue("log_file", std::string()));
        check_edit_accepted(highs.resetOptions());
    }
} // namespace hylix
