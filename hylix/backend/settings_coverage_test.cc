// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The table that makes "every setting is typed" checkable: one row per option of HiGHS, in exactly one of two lists.
// An option is lent, by the typed constant that names it, or withheld, with the reason it cannot be set through the
// library at all. The test walks HiGHS's own list of options and fails on a name in no list or in two, and on a row
// whose key HiGHS does not have, so that moving the pin of HiGHS cannot silently add an option the library neither
// types nor withholds.
//
// For each lent row it reads HiGHS's record of the option and checks that the kind the setting travels as is the
// record's; that the default the row names, the one the doc of its constant states, is the record's, and that a
// fresh model reads it; and that the values the row names are set and read back: every enumerator of an enum, every
// flag of a set, and of a number the least and the greatest value its doc states, which the row also holds to the
// record's range.

#include <algorithm>
#include <array>
#include <concepts>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsOptions.h"
#include "highs/lp_data/HighsStatus.h"

#include "hylix/model/model.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codes.h"
#include "hylix/solve/setting_words.h"
#include "hylix/solve/settings/barrier.h"
#include "hylix/solve/settings/first_order.h"
#include "hylix/solve/settings/iis.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/model_limits.h"
#include "hylix/solve/settings/presolve.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/settings/simplex.h"
#include "hylix/solve/settings/tolerances.h"
#include "hylix/solve/thread_count.h"

namespace hylix
{
    namespace
    {

        // Why an option is withheld: it cannot be set through the library at all.
        enum class WithheldBecause
        {
            // A typed call of the interface does its work, by id and typed, where the option would have HiGHS write or
            // read a file of its own around a run. `ranging`, which adds ranging to a solution file, is
            // `Model::ranging`. The model's file is `Model::write`, `write_model_file`, which HiGHS writes before a
            // run, and `Model::read`, which reads by HiGHS's defaults of a new model and so takes no setting of the MPS
            // reader, `mps_parser_type_free` and `keep_n_rows`, as no static call can. A solution file and its styles,
            // `solution_file`, `write_solution_style` and `glpsol_cost_row_location`, are `Solution` and
            // `DualSolution`; a point read to start from, `read_solution_file`, is `Model::set_start`; a basis written
            // or read, `write_basis_file` and `read_basis_file`, is `Model::current_basis` and `Model::set_basis`; the
            // model of an infeasible subsystem, `write_iis_model_file`, is `Model::compute_iis`. Each improving
            // solution of a tree search, which HiGHS would keep, `mip_improving_solution_save`, or write to a file,
            // `mip_improving_solution_file` and `mip_improving_solution_report_sparse`, is handed to the model's
            // incumbent handler, `Model::on_incumbent`, which keeps or writes it as the caller wishes.
            kTypedCall,
            // It is a developer's switch of HiGHS: a level of debugging or analysis, an experiment HiGHS marks
            // advanced (iCrash), a scaling that makes every run fail, or data of HiGHS's own analysis no call of the
            // library reads.
            kDeveloper,
            // It serves what the first scope of the library leaves out: a quadratic objective, several objectives.
            kOutOfScope,
            // HiGHS marks it deprecated, by a comment beside its member in `HighsOptionsStruct`
            // (`lp_data/HighsOptions.h`): "Three bools are deprecated: remove in V2.0".
            kDeprecated,
            // No code of HiGHS changes what it does by it, in any build: nothing reads it, or what reads it does the
            // same for every value. Three such records say so themselves: "redundant option!". `mip_report_level`
            // sets a frequency of the tree search's log, `dispfreq`, that nothing reads
            // (`HighsMipSolverData.cpp:812-817`). `write_presolved_model_file` is read by HiGHS's executable alone
            // (`app/RunHighs.cpp`), never by the library.
            kNoEffect,
            // Only code this build leaves out acts on it: HiPO, which needs a library the build does not fetch. Every
            // value the build accepts does the same; the methods that would read it are refused
            // (`highs_options_behaviour_test.cc`).
            kNotInThisBuild,
        };

        // A row of an option withheld.
        struct WithheldRow
        {
            // The name of the option in HiGHS.
            std::string_view key;
            // Why it is withheld.
            WithheldBecause reason;
        };

        // A row of an option lent: the key its setting names, and the check of the setting against HiGHS's record.
        struct LentRow
        {
            // The name of the option in HiGHS, read from the setting.
            std::string_view key;
            // The check of the setting against the record.
            std::function<void()> check;
        };

        // The kind of HiGHS a value travels as.
        template<typename Encoded>
            requires(SettingEncoding<Encoded>)
        HighsOptionType kind_of()
        {
            if constexpr (std::same_as<Encoded, bool>)
            {
                return HighsOptionType::kBool;
            }
            else if constexpr (std::same_as<Encoded, std::int32_t>)
            {
                return HighsOptionType::kInt;
            }
            else if constexpr (std::same_as<Encoded, double>)
            {
                return HighsOptionType::kDouble;
            }
            else
            {
                return HighsOptionType::kString;
            }
        }

        // The default of HiGHS's record of the option `key`.
        template<typename Encoded>
            requires(SettingEncoding<Encoded>)
        Encoded record_default(const Highs& records, const std::string& key)
        {
            Encoded value{};
            HighsStatus status = HighsStatus::kError;
            if constexpr (std::same_as<Encoded, bool>)
            {
                status = records.getBoolOptionValues(key, nullptr, &value);
            }
            else if constexpr (std::same_as<Encoded, std::int32_t>)
            {
                status = records.getIntOptionValues(key, nullptr, nullptr, nullptr, &value);
            }
            else if constexpr (std::same_as<Encoded, double>)
            {
                status = records.getDoubleOptionValues(key, nullptr, nullptr, nullptr, &value);
            }
            else
            {
                status = records.getStringOptionValues(key, nullptr, &value);
            }
            EXPECT_EQ(status, HighsStatus::kOk) << key;
            return value;
        }

        // The least and the greatest value of HiGHS's record of the numeric option `key`.
        template<typename Encoded>
            requires(std::same_as<Encoded, std::int32_t> || std::same_as<Encoded, double>)
        std::array<Encoded, 2> record_range(const Highs& records, const std::string& key)
        {
            std::array<Encoded, 2> range{};
            if constexpr (std::same_as<Encoded, std::int32_t>)
            {
                EXPECT_EQ(records.getIntOptionValues(key, nullptr, &range[0], &range[1]), HighsStatus::kOk) << key;
            }
            else
            {
                EXPECT_EQ(records.getDoubleOptionValues(key, nullptr, &range[0], &range[1]), HighsStatus::kOk) << key;
            }
            return range;
        }

        // Checks that `setting` travels as the kind of its record, that the default its doc states is the record's,
        // and that a fresh model reads it.
        template<typename T, typename Codec>
            requires(SettingValue<T> && SettingCodecOf<Codec, T>)
        void check_kind_and_default(const Setting<T, Codec>& setting, const T& documented_default)
        {
            using Encoded = typename Codec::Encoded;
            const std::string key(setting.name());
            const Highs records;
            HighsOptionType type = HighsOptionType::kBool;
            ASSERT_EQ(records.getOptionType(key, &type), HighsStatus::kOk) << key;

            EXPECT_EQ(type, kind_of<Encoded>()) << key;
            EXPECT_EQ(Codec::encode(documented_default), record_default<Encoded>(records, key)) << key;
            const Model model;
            EXPECT_TRUE(model.get(setting) == documented_default) << key;
        }

        // Checks that each of `values` is set and read back.
        template<typename T, typename Codec, typename Values>
            requires(SettingValue<T> && SettingCodecOf<Codec, T> && std::ranges::input_range<const Values&> &&
                     std::same_as<std::ranges::range_value_t<Values>, T>)
        void check_values(const Setting<T, Codec>& setting, const Values& values)
        {
            Model model;
            model.set(LogSettings::kToConsole, false);
            for (const T& value : values)
            {
                model.set(setting, value);
                EXPECT_TRUE(model.get(setting) == value) << setting.name();
            }
        }

        // Checks that the record of the numeric `setting` has the least and the greatest value its doc states.
        template<typename T, typename Codec>
            requires(SettingValue<T> && SettingCodecOf<Codec, T> &&
                     (std::same_as<typename Codec::Encoded, std::int32_t> ||
                      std::same_as<typename Codec::Encoded, double>))
        void check_record_range(const Setting<T, Codec>& setting, const typename Codec::Encoded least,
                                const typename Codec::Encoded greatest)
        {
            using Encoded = typename Codec::Encoded;
            const std::string key(setting.name());
            const Highs records;
            const std::array<Encoded, 2> range = record_range<Encoded>(records, key);

            EXPECT_EQ(range[0], least) << key;
            EXPECT_EQ(range[1], greatest) << key;
        }

        // Checks that the record of the numeric `setting` has the least and the greatest value its doc states, and
        // that both are set and read back.
        template<typename T, typename Codec>
            requires(SettingValue<T> && SettingCodecOf<Codec, T> &&
                     (std::same_as<typename Codec::Encoded, std::int32_t> ||
                      std::same_as<typename Codec::Encoded, double>))
        void check_range(const Setting<T, Codec>& setting, const typename Codec::Encoded least,
                         const typename Codec::Encoded greatest)
        {
            check_record_range(setting, least, greatest);
            check_values(setting, std::array{Codec::decode(least), Codec::decode(greatest)});
        }

        // Every enumerator of the word enum `E`.
        template<typename E>
            requires(WordEnum<E>)
        std::vector<E> every()
        {
            std::vector<E> values;
            for (const SettingWord<E>& entry : setting_words(std::type_identity<E>{}))
            {
                values.push_back(entry.value);
            }
            return values;
        }

        // Every enumerator of the code enum `E`.
        template<typename E>
            requires(CodeEnum<E>)
        std::vector<E> every_code()
        {
            std::vector<E> values;
            for (const SettingCode<E>& entry : setting_codes(std::type_identity<E>{}))
            {
                values.push_back(entry.value);
            }
            return values;
        }

        // Every single flag of the enum of bits `E`, the empty set and the set of every flag.
        template<typename E>
            requires(BitEnum<E>)
        std::vector<Flags<E>> every_flag()
        {
            std::vector<Flags<E>> values{Flags<E>{}};
            Flags<E> all;
            for (const SettingCode<E>& entry : setting_codes(std::type_identity<E>{}))
            {
                values.push_back(Flags<E>{entry.value});
                all = all | Flags<E>{entry.value};
            }
            values.push_back(all);
            return values;
        }

        // The row of a lent `setting`, checked by its kind, the default its doc states, and `check`.
        template<typename T, typename Codec>
            requires(SettingValue<T> && SettingCodecOf<Codec, T>)
        LentRow lent(const Setting<T, Codec>& setting, const T& documented_default, std::function<void()> check)
        {
            return LentRow{
                .key = setting.name(),
                .check =
                    [setting, documented_default, check = std::move(check)]
            {
                check_kind_and_default(setting, documented_default);
                check();
            },
            };
        }

        constexpr double kInfinity = std::numeric_limits<double>::infinity();
        constexpr std::int32_t kLargestIndex = std::numeric_limits<std::int32_t>::max();

        // The options lent, each by its constant.
        std::vector<LentRow> lent_rows()
        {
            const std::filesystem::path log = std::filesystem::path(::testing::TempDir()) / "hylix_coverage_log.txt";
            std::vector<LentRow> rows;
            rows.push_back(lent(RunSettings::kTimeLimit, Limit<Seconds>::none(), []
            {
                check_range(RunSettings::kTimeLimit, 0.0, kInfinity);
            }));
            rows.push_back(lent(RunSettings::kThreads, std::optional<ThreadCount>(), []
            {
                check_range(RunSettings::kThreads, 0, kLargestIndex);
                check_values(RunSettings::kThreads,
                             std::array{std::optional(ThreadCount::of(3)), std::optional(ThreadCount::one())});
            }));
            rows.push_back(lent(RunSettings::kRandomSeed, 0, []
            {
                check_range(RunSettings::kRandomSeed, 0, kLargestIndex);
            }));
            rows.push_back(lent(RunSettings::kMethod, Method::kChoose, []
            {
                check_values(RunSettings::kMethod, every<Method>());
            }));
            rows.push_back(lent(RunSettings::kPresolve, OnOffChoose::kChoose, []
            {
                check_values(RunSettings::kPresolve, every<OnOffChoose>());
            }));
            rows.push_back(lent(RunSettings::kParallel, OnOffChoose::kChoose, []
            {
                check_values(RunSettings::kParallel, every<OnOffChoose>());
            }));
            rows.push_back(lent(RunSettings::kCrossover, OnOffChoose::kOn, []
            {
                check_values(RunSettings::kCrossover, every<OnOffChoose>());
            }));
            rows.push_back(lent(RunSettings::kSolveRelaxation, false, []
            {
                check_values(RunSettings::kSolveRelaxation, std::array{true, false});
            }));
            rows.push_back(lent(RunSettings::kUseWarmStart, true, []
            {
                check_values(RunSettings::kUseWarmStart, std::array{false, true});
            }));
            rows.push_back(lent(LogSettings::kOutput, true, []
            {
                check_values(LogSettings::kOutput, std::array{false, true});
            }));
            rows.push_back(lent(LogSettings::kToConsole, true, []
            {
                check_values(LogSettings::kToConsole, std::array{false, true});
            }));
            rows.push_back(lent(LogSettings::kFile, std::optional<std::filesystem::path>(), [log]
            {
                check_values(LogSettings::kFile,
                             std::array<std::optional<std::filesystem::path>, 2>{log, std::nullopt});
                std::filesystem::remove(log);
            }));
            rows.push_back(lent(LogSettings::kTimeless, false, []
            {
                check_values(LogSettings::kTimeless, std::array{true, false});
            }));
            rows.push_back(lent(LogSettings::kGitHash, true, []
            {
                check_values(LogSettings::kGitHash, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kNodeLimit, Limit<std::int32_t>::none(), []
            {
                check_range(MipSettings::kNodeLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(ToleranceSettings::kPrimalFeasibility, 1e-7, []
            {
                check_range(ToleranceSettings::kPrimalFeasibility, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ToleranceSettings::kDualFeasibility, 1e-7, []
            {
                check_range(ToleranceSettings::kDualFeasibility, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ToleranceSettings::kPrimalResidual, 1e-7, []
            {
                check_range(ToleranceSettings::kPrimalResidual, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ToleranceSettings::kDualResidual, 1e-7, []
            {
                check_range(ToleranceSettings::kDualResidual, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ToleranceSettings::kOptimality, 1e-7, []
            {
                check_range(ToleranceSettings::kOptimality, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ToleranceSettings::kKkt, 1e-7, []
            {
                check_range(ToleranceSettings::kKkt, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ToleranceSettings::kIntegrality, 1e-6, []
            {
                check_range(ToleranceSettings::kIntegrality, 1e-10, kInfinity);
            }));
            rows.push_back(lent(ModelLimitSettings::kInfiniteCost, 1e20, []
            {
                check_range(ModelLimitSettings::kInfiniteCost, 1e15, kInfinity);
            }));
            rows.push_back(lent(ModelLimitSettings::kInfiniteBound, 1e20, []
            {
                check_range(ModelLimitSettings::kInfiniteBound, 1e15, kInfinity);
            }));
            rows.push_back(lent(ModelLimitSettings::kSmallMatrixValue, 1e-9, []
            {
                check_range(ModelLimitSettings::kSmallMatrixValue, 1e-12, kInfinity);
            }));
            rows.push_back(lent(ModelLimitSettings::kLargeMatrixValue, 1e15, []
            {
                check_range(ModelLimitSettings::kLargeMatrixValue, 1.0, kInfinity);
            }));
            rows.push_back(lent(RunSettings::kObjectiveBound, Limit<double>::none(), []
            {
                check_record_range(RunSettings::kObjectiveBound, -kInfinity, kInfinity);
                check_values(RunSettings::kObjectiveBound,
                             std::array{Limit<double>::at(-1e30), Limit<double>::at(17.5), Limit<double>::none()});
            }));
            rows.push_back(lent(RunSettings::kObjectiveTarget, Limit<double>::none(), []
            {
                check_record_range(RunSettings::kObjectiveTarget, -kInfinity, kInfinity);
                check_values(RunSettings::kObjectiveTarget,
                             std::array{Limit<double>::at(1e30), Limit<double>::at(-2.0), Limit<double>::none()});
            }));
            rows.push_back(lent(RunSettings::kAllowInfeasibleOrUnbounded, false, []
            {
                check_values(RunSettings::kAllowInfeasibleOrUnbounded, std::array{true, false});
            }));
            rows.push_back(lent(RunSettings::kObjectiveScaleExponent, 0, []
            {
                check_record_range(RunSettings::kObjectiveScaleExponent, -kLargestIndex, kLargestIndex);
                check_values(RunSettings::kObjectiveScaleExponent, std::array{-511, 511});
            }));
            rows.push_back(lent(RunSettings::kBoundScaleExponent, 0, []
            {
                check_record_range(RunSettings::kBoundScaleExponent, -kLargestIndex, kLargestIndex);
                check_values(RunSettings::kBoundScaleExponent, std::array{-511, 511});
            }));
            rows.push_back(lent(MipSettings::kStallNodeLimit, Limit<std::int32_t>::none(), []
            {
                check_range(MipSettings::kStallNodeLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kStartNodeLimit, Limit<std::int32_t>::at(500), []
            {
                check_range(MipSettings::kStartNodeLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kLeafLimit, Limit<std::int32_t>::none(), []
            {
                check_range(MipSettings::kLeafLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kImprovingSolutionLimit, Limit<std::int32_t>::none(), []
            {
                check_range(MipSettings::kImprovingSolutionLimit, 1, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kRelativeGap, 1e-4, []
            {
                check_range(MipSettings::kRelativeGap, 0.0, kInfinity);
            }));
            rows.push_back(lent(MipSettings::kAbsoluteGap, 1e-6, []
            {
                check_range(MipSettings::kAbsoluteGap, 0.0, kInfinity);
            }));
            rows.push_back(lent(MipSettings::kHeuristicEffort, 0.05, []
            {
                check_range(MipSettings::kHeuristicEffort, 0.0, 1.0);
            }));
            rows.push_back(lent(MipSettings::kRunFeasibilityJump, true, []
            {
                check_values(MipSettings::kRunFeasibilityJump, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kRunRins, true, []
            {
                check_values(MipSettings::kRunRins, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kRunRens, true, []
            {
                check_values(MipSettings::kRunRens, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kRunRootReducedCost, true, []
            {
                check_values(MipSettings::kRunRootReducedCost, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kRunZiRound, false, []
            {
                check_values(MipSettings::kRunZiRound, std::array{true, false});
            }));
            rows.push_back(lent(MipSettings::kRunShifting, false, []
            {
                check_values(MipSettings::kRunShifting, std::array{true, false});
            }));
            rows.push_back(lent(MipSettings::kDetectSymmetry, true, []
            {
                check_values(MipSettings::kDetectSymmetry, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kAllowRestart, true, []
            {
                check_values(MipSettings::kAllowRestart, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kRootPresolveOnly, false, []
            {
                check_values(MipSettings::kRootPresolveOnly, std::array{true, false});
            }));
            rows.push_back(lent(MipSettings::kAllowCutSeparationAtNodes, true, []
            {
                check_values(MipSettings::kAllowCutSeparationAtNodes, std::array{false, true});
            }));
            rows.push_back(lent(MipSettings::kProbingLifting, ProbingLifting::kOff, []
            {
                check_record_range(MipSettings::kProbingLifting, -1, kLargestIndex);
                check_values(MipSettings::kProbingLifting, every_code<ProbingLifting>());
            }));
            rows.push_back(lent(MipSettings::kRelaxationCutAgeLimit, 10, []
            {
                check_range(MipSettings::kRelaxationCutAgeLimit, 0, 32767);
            }));
            rows.push_back(lent(MipSettings::kCutPoolAgeLimit, 30, []
            {
                check_range(MipSettings::kCutPoolAgeLimit, 0, 1000);
            }));
            rows.push_back(lent(MipSettings::kCutPoolSoftLimit, 10000, []
            {
                check_range(MipSettings::kCutPoolSoftLimit, 1, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kPseudoCostReliableObservations, 8, []
            {
                check_range(MipSettings::kPseudoCostReliableObservations, 0, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kMinCliqueEntriesForParallelism, 100000, []
            {
                check_range(MipSettings::kMinCliqueEntriesForParallelism, 0, kLargestIndex);
            }));
            rows.push_back(lent(MipSettings::kMinLoggingInterval, Seconds{5.0}, []
            {
                check_range(MipSettings::kMinLoggingInterval, 0.0, kInfinity);
            }));
            rows.push_back(lent(MipSettings::kRelaxationMethod, RelaxationMethod::kChoose, []
            {
                check_values(MipSettings::kRelaxationMethod, every<RelaxationMethod>());
            }));
            rows.push_back(lent(SimplexSettings::kStrategy, SimplexStrategy::kDual, []
            {
                check_record_range(SimplexSettings::kStrategy, 0, 4);
                check_values(SimplexSettings::kStrategy, every_code<SimplexStrategy>());
            }));
            rows.push_back(lent(SimplexSettings::kScaling, SimplexScaling::kEquilibration, []
            {
                check_record_range(SimplexSettings::kScaling, 0, 4);
                check_values(SimplexSettings::kScaling, every_code<SimplexScaling>());
            }));
            rows.push_back(lent(SimplexSettings::kDualEdgeWeight, EdgeWeight::kChoose, []
            {
                check_record_range(SimplexSettings::kDualEdgeWeight, -1, 2);
                check_values(SimplexSettings::kDualEdgeWeight, every_code<EdgeWeight>());
            }));
            rows.push_back(lent(SimplexSettings::kPrimalEdgeWeight, EdgeWeight::kChoose, []
            {
                check_record_range(SimplexSettings::kPrimalEdgeWeight, -1, 2);
                check_values(SimplexSettings::kPrimalEdgeWeight, every_code<EdgeWeight>());
            }));
            rows.push_back(lent(SimplexSettings::kIterationLimit, Limit<std::int32_t>::none(), []
            {
                check_range(SimplexSettings::kIterationLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(SimplexSettings::kUpdateLimit, 5000, []
            {
                check_range(SimplexSettings::kUpdateLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(SimplexSettings::kMinConcurrency, 1, []
            {
                check_range(SimplexSettings::kMinConcurrency, 1, 8);
            }));
            rows.push_back(lent(SimplexSettings::kMaxConcurrency, 8, []
            {
                check_range(SimplexSettings::kMaxConcurrency, 1, 8);
            }));
            rows.push_back(lent(SimplexSettings::kDualize, OnOffChoose::kOff, []
            {
                check_record_range(SimplexSettings::kDualize, -1, 1);
                check_values(SimplexSettings::kDualize, every<OnOffChoose>());
            }));
            rows.push_back(lent(SimplexSettings::kPermute, OnOffChoose::kOff, []
            {
                check_record_range(SimplexSettings::kPermute, -1, 1);
                check_values(SimplexSettings::kPermute, every<OnOffChoose>());
            }));
            rows.push_back(lent(SimplexSettings::kPricing, SimplexPricing::kRowSwitchColumnSwitch, []
            {
                check_record_range(SimplexSettings::kPricing, 0, 3);
                check_values(SimplexSettings::kPricing, every_code<SimplexPricing>());
            }));
            rows.push_back(lent(SimplexSettings::kUnscaledSolution, SimplexUnscaledSolution::kRefine, []
            {
                check_record_range(SimplexSettings::kUnscaledSolution, 0, 2);
                check_values(SimplexSettings::kUnscaledSolution, every_code<SimplexUnscaledSolution>());
            }));
            rows.push_back(lent(SimplexSettings::kMatrixScaleExponentLimit, 20, []
            {
                check_range(SimplexSettings::kMatrixScaleExponentLimit, 0, 30);
            }));
            rows.push_back(lent(SimplexSettings::kDualCleanupLevelLimit, 1, []
            {
                check_range(SimplexSettings::kDualCleanupLevelLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(SimplexSettings::kDualPhase1CleanupLevelLimit, 2, []
            {
                check_range(SimplexSettings::kDualPhase1CleanupLevelLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(SimplexSettings::kAvoidUnnecessaryRefactor, true, []
            {
                check_values(SimplexSettings::kAvoidUnnecessaryRefactor, std::array{false, true});
            }));
            rows.push_back(lent(SimplexSettings::kRefactorErrorTolerance, 1e-8, []
            {
                check_range(SimplexSettings::kRefactorErrorTolerance, -kInfinity, kInfinity);
            }));
            rows.push_back(lent(SimplexSettings::kDevexSwitchErrorThreshold, 10.0, []
            {
                check_range(SimplexSettings::kDevexSwitchErrorThreshold, 1.0, kInfinity);
            }));
            rows.push_back(lent(SimplexSettings::kDualCostPerturbation, 1.0, []
            {
                check_range(SimplexSettings::kDualCostPerturbation, 0.0, kInfinity);
            }));
            rows.push_back(lent(SimplexSettings::kPrimalBoundPerturbation, 1.0, []
            {
                check_range(SimplexSettings::kPrimalBoundPerturbation, 0.0, kInfinity);
            }));
            rows.push_back(lent(SimplexSettings::kDualPivotGrowthTolerance, 1e-9, []
            {
                check_range(SimplexSettings::kDualPivotGrowthTolerance, 1e-12, kInfinity);
            }));
            rows.push_back(lent(SimplexSettings::kFactorPivotThreshold, 0.1, []
            {
                check_range(SimplexSettings::kFactorPivotThreshold, 8e-4, 0.5);
            }));
            rows.push_back(lent(SimplexSettings::kFactorPivotTolerance, 1e-10, []
            {
                check_range(SimplexSettings::kFactorPivotTolerance, 0.0, 1.0);
            }));
            rows.push_back(lent(SimplexSettings::kCheckLessInfeasibleDualSteepestEdge, true, []
            {
                check_values(SimplexSettings::kCheckLessInfeasibleDualSteepestEdge, std::array{false, true});
            }));
            rows.push_back(lent(SimplexSettings::kUseLessInfeasibleDualSteepestEdge, true, []
            {
                check_values(SimplexSettings::kUseLessInfeasibleDualSteepestEdge, std::array{false, true});
            }));
            rows.push_back(lent(BarrierSettings::kOptimalityTolerance, 1e-8, []
            {
                check_range(BarrierSettings::kOptimalityTolerance, 1e-12, kInfinity);
            }));
            rows.push_back(lent(BarrierSettings::kIterationLimit, Limit<std::int32_t>::none(), []
            {
                check_range(BarrierSettings::kIterationLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(BarrierSettings::kCrossoverStartTolerance, 1e-8, []
            {
                check_range(BarrierSettings::kCrossoverStartTolerance, 1e-12, kInfinity);
            }));
            rows.push_back(lent(BarrierSettings::kDualization, BarrierDualization::kByShape, []
            {
                check_record_range(BarrierSettings::kDualization, -1, 3);
                check_values(BarrierSettings::kDualization, every_code<BarrierDualization>());
            }));
            rows.push_back(lent(BarrierSettings::kCentring, false, []
            {
                check_values(BarrierSettings::kCentring, std::array{true, false});
            }));
            rows.push_back(lent(BarrierSettings::kCentringStepLimit, 5, []
            {
                check_range(BarrierSettings::kCentringStepLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(BarrierSettings::kCentringRatioTolerance, 100.0, []
            {
                check_range(BarrierSettings::kCentringRatioTolerance, 0.0, kInfinity);
            }));
            rows.push_back(lent(FirstOrderSettings::kIterationLimit, Limit<std::int32_t>::none(), []
            {
                check_range(FirstOrderSettings::kIterationLimit, 0, kLargestIndex);
            }));
            rows.push_back(lent(FirstOrderSettings::kOptimalityTolerance, 1e-7, []
            {
                check_range(FirstOrderSettings::kOptimalityTolerance, 1e-10, kInfinity);
            }));
            rows.push_back(lent(FirstOrderSettings::kScaling,
                                (Flags<FirstOrderScaling>{FirstOrderScaling::kRuiz, FirstOrderScaling::kPockChambolle}),
                                []
            {
                check_record_range(FirstOrderSettings::kScaling, 0, 7);
                check_values(FirstOrderSettings::kScaling, every_flag<FirstOrderScaling>());
            }));
            rows.push_back(lent(FirstOrderSettings::kRuizIterations, 10, []
            {
                check_range(FirstOrderSettings::kRuizIterations, 0, kLargestIndex);
            }));
            rows.push_back(lent(FirstOrderSettings::kRestart, true, []
            {
                check_record_range(FirstOrderSettings::kRestart, 0, 2);
                check_values(FirstOrderSettings::kRestart, std::array{false, true});
            }));
            rows.push_back(lent(FirstOrderSettings::kStepSize, FirstOrderStepSize::kAdaptive, []
            {
                check_record_range(FirstOrderSettings::kStepSize, 0, 3);
                check_values(FirstOrderSettings::kStepSize, every_code<FirstOrderStepSize>());
            }));
            rows.push_back(lent(PresolveSettings::kMode, PresolveMode::kChoose, []
            {
                check_record_range(PresolveSettings::kMode, 0, 3);
                check_values(PresolveSettings::kMode, every_code<PresolveMode>());
            }));
            rows.push_back(lent(PresolveSettings::kReductionLimit, Limit<std::int32_t>::none(), []
            {
                check_record_range(PresolveSettings::kReductionLimit, -1, kLargestIndex);
                check_values(PresolveSettings::kReductionLimit,
                             std::array{
                                 Limit<std::int32_t>::at(0),
                                 Limit<std::int32_t>::at(kLargestIndex - 1),
                                 Limit<std::int32_t>::none(),
                             });
            }));
            rows.push_back(lent(PresolveSettings::kRestartReductionLimit, Limit<std::int32_t>::none(), []
            {
                check_record_range(PresolveSettings::kRestartReductionLimit, -1, kLargestIndex);
                check_values(PresolveSettings::kRestartReductionLimit,
                             std::array{
                                 Limit<std::int32_t>::at(1),
                                 Limit<std::int32_t>::at(1073741823),
                                 Limit<std::int32_t>::none(),
                             });
            }));
            rows.push_back(lent(PresolveSettings::kRulesOff, Flags<PresolveRule>{}, []
            {
                check_record_range(PresolveSettings::kRulesOff, 0, kLargestIndex);
                check_values(PresolveSettings::kRulesOff, every_flag<PresolveRule>());
            }));
            rows.push_back(lent(PresolveSettings::kSubstitutionFillIn, 10, []
            {
                check_range(PresolveSettings::kSubstitutionFillIn, 0, kLargestIndex);
            }));
            rows.push_back(lent(PresolveSettings::kPivotThreshold, 0.01, []
            {
                check_range(PresolveSettings::kPivotThreshold, 8e-4, 0.5);
            }));
            rows.push_back(lent(PresolveSettings::kFourierMotzkinObjective, false, []
            {
                check_values(PresolveSettings::kFourierMotzkinObjective, std::array{true, false});
            }));
            rows.push_back(lent(IisSettings::kStrategy, Flags<IisStrategy>{}, []
            {
                check_record_range(IisSettings::kStrategy, 0, 31);
                // A set that is not empty holds `kFromLp` or `kIrreducible`: the codec admits no other.
                check_values(IisSettings::kStrategy,
                             std::array{
                                 Flags<IisStrategy>{},
                                 Flags<IisStrategy>{IisStrategy::kFromLp},
                                 Flags<IisStrategy>{IisStrategy::kIrreducible},
                                 Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kColumnPriority},
                                 Flags<IisStrategy>{IisStrategy::kIrreducible, IisStrategy::kRelaxation},
                                 Flags<IisStrategy>{
                                     IisStrategy::kFromLp,
                                     IisStrategy::kIrreducible,
                                     IisStrategy::kColumnPriority,
                                     IisStrategy::kRelaxation,
                                 },
                             });
            }));
            rows.push_back(lent(IisSettings::kTimeLimit, Limit<Seconds>::none(), []
            {
                check_range(IisSettings::kTimeLimit, 0.0, kInfinity);
            }));
            return rows;
        }

        // The options withheld, each with its reason.
        constexpr std::array<WithheldRow, 59> kWithheld = {{
            {.key = "read_solution_file", .reason = WithheldBecause::kTypedCall},
            {.key = "read_basis_file", .reason = WithheldBecause::kTypedCall},
            {.key = "write_model_file", .reason = WithheldBecause::kTypedCall},
            {.key = "solution_file", .reason = WithheldBecause::kTypedCall},
            {.key = "write_basis_file", .reason = WithheldBecause::kTypedCall},
            {.key = "write_presolved_model_file", .reason = WithheldBecause::kNoEffect},
            {.key = "write_iis_model_file", .reason = WithheldBecause::kTypedCall},
            {.key = "write_solution_style", .reason = WithheldBecause::kTypedCall},
            {.key = "glpsol_cost_row_location", .reason = WithheldBecause::kTypedCall},
            {.key = "mps_parser_type_free", .reason = WithheldBecause::kTypedCall},
            {.key = "keep_n_rows", .reason = WithheldBecause::kTypedCall},
            {.key = "mip_improving_solution_save", .reason = WithheldBecause::kTypedCall},
            {.key = "mip_improving_solution_report_sparse", .reason = WithheldBecause::kTypedCall},
            {.key = "mip_improving_solution_file", .reason = WithheldBecause::kTypedCall},
            {.key = "highs_debug_level", .reason = WithheldBecause::kDeveloper},
            {.key = "highs_analysis_level", .reason = WithheldBecause::kDeveloper},
            {.key = "log_dev_level", .reason = WithheldBecause::kDeveloper},
            {.key = "test_qp_oracle", .reason = WithheldBecause::kDeveloper},
            {.key = "presolve_rule_test", .reason = WithheldBecause::kDeveloper},
            {.key = "mip_search_simulate_concurrency", .reason = WithheldBecause::kDeveloper},
            {.key = "write_matrix_image", .reason = WithheldBecause::kDeveloper},
            {.key = "write_hessian_image", .reason = WithheldBecause::kDeveloper},
            {.key = "qp_allow_hot_start", .reason = WithheldBecause::kOutOfScope},
            {.key = "qp_iteration_limit", .reason = WithheldBecause::kOutOfScope},
            {.key = "qp_nullspace_limit", .reason = WithheldBecause::kOutOfScope},
            {.key = "qp_regularization_value", .reason = WithheldBecause::kOutOfScope},
            {.key = "blend_multi_objectives", .reason = WithheldBecause::kOutOfScope},
            {.key = "write_model_to_file", .reason = WithheldBecause::kDeprecated},
            {.key = "write_presolved_model_to_file", .reason = WithheldBecause::kDeprecated},
            {.key = "write_solution_to_file", .reason = WithheldBecause::kDeprecated},
            {.key = "ranging", .reason = WithheldBecause::kTypedCall},
            {.key = "mip_report_level", .reason = WithheldBecause::kNoEffect},
            {.key = "mip_ipm_solver", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "simplex_crash_strategy", .reason = WithheldBecause::kNoEffect},
            {.key = "allowed_cost_scale_factor", .reason = WithheldBecause::kNoEffect},
            {.key = "dual_steepest_edge_weight_error_tolerance", .reason = WithheldBecause::kNoEffect},
            {.key = "use_original_HFactor_logic", .reason = WithheldBecause::kNoEffect},
            {.key = "cost_scale_factor", .reason = WithheldBecause::kDeveloper},
            {.key = "hipo_system", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_parallel_type", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_parallel_force", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_parallel_forbid", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_ordering", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_factor", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_block_size", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "hipo_serial_blas", .reason = WithheldBecause::kNotInThisBuild},
            {.key = "pdlp_restart_strategy", .reason = WithheldBecause::kNoEffect},
            {.key = "presolve_rule_logging", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_dualize", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_strategy", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_starting_weight", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_iterations", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_approx_iter", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_exact", .reason = WithheldBecause::kDeveloper},
            {.key = "icrash_breakpoints", .reason = WithheldBecause::kDeveloper},
            {.key = "presolve_remove_slacks", .reason = WithheldBecause::kNoEffect},
            {.key = "lp_presolve_requires_basis_postsolve", .reason = WithheldBecause::kNoEffect},
            {.key = "use_implied_bounds_from_presolve", .reason = WithheldBecause::kNoEffect},
        }};

        // Every key of the two lists, the lent first.
        std::vector<std::string_view> every_row_key()
        {
            std::vector<std::string_view> keys;
            for (const LentRow& row : lent_rows())
            {
                keys.push_back(row.key);
            }
            for (const WithheldRow& row : kWithheld)
            {
                keys.push_back(row.key);
            }
            return keys;
        }

        // The names of every option of HiGHS, in HiGHS's order: every record of its options, the advanced ones
        // among them, which `getNumOptions` and `getOptionName` leave out.
        std::vector<std::string> highs_option_names()
        {
            const Highs highs;
            std::vector<std::string> names;
            for (const OptionRecord* const record : highs.getOptions().records)
            {
                names.push_back(record->name);
            }
            return names;
        }

        TEST(SettingsCoverageTest, EveryOptionOfHighsIsInExactlyOneList)
        {
            const std::vector<std::string_view> keys = every_row_key();

            for (const std::string& name : highs_option_names())
            {
                EXPECT_EQ(std::ranges::count(keys, std::string_view(name)), 1)
                    << "the option `" << name << "` of HiGHS should be lent or withheld, once";
            }
        }

        TEST(SettingsCoverageTest, EveryRowNamesAnOptionOfHighs)
        {
            const std::vector<std::string> names = highs_option_names();

            for (const std::string_view key : every_row_key())
            {
                EXPECT_EQ(std::ranges::count(names, std::string(key)), 1)
                    << "a row names `" << key << "`, which is no option of HiGHS";
            }
        }

        TEST(SettingsCoverageTest, EveryLentSettingHoldsToItsRecord)
        {
            for (const LentRow& row : lent_rows())
            {
                SCOPED_TRACE(row.key);
                row.check();
            }
        }

        TEST(SettingsCoverageTest, TheListsHaveTheirSizes)
        {
            EXPECT_EQ(lent_rows().size(), 103);
            EXPECT_EQ(kWithheld.size(), 59);
            EXPECT_EQ(highs_option_names().size(), 103 + 59);
        }

    } // namespace
} // namespace hylix
