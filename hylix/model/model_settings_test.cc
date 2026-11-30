// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The typed settings of a model: set, read and reset through `Model`, each read from HiGHS's live options. Each test
// runs on a fresh model and on one that added and removed elements first (`testing::ModelHistory`).

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/model/model.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_words.h"
#include "hylix/solve/settings/barrier.h"
#include "hylix/solve/settings/first_order.h"
#include "hylix/solve/settings/iis.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/presolve.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/settings/simplex.h"
#include "hylix/solve/settings/tolerances.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/model_history.h"

namespace hylix
{
    namespace
    {

        // What `set` takes: a setting and a value for it.
        template<typename S, typename V>
        concept Sets =
            requires(Model& model, const S& setting, V&& value) { model.set(setting, std::forward<V>(value)); };

        static_assert(Sets<Setting<Limit<Seconds>>, Limit<Seconds>>);
        // A limit is written as its value, of its own type, or as `kNoLimit`.
        static_assert(Sets<Setting<Limit<Seconds>>, Seconds> && Sets<Setting<Limit<Seconds>>, std::chrono::seconds> &&
                      Sets<Setting<Limit<Seconds>>, std::chrono::milliseconds>);
        static_assert(Sets<Setting<Limit<std::int32_t>>, int> && Sets<Setting<Limit<double>>, double>);
        static_assert(Sets<Setting<Limit<Seconds>>, NoLimit> && Sets<Setting<Limit<std::int32_t>>, NoLimit> &&
                      Sets<Setting<Limit<double>>, NoLimit>);
        static_assert(Sets<decltype(RunSettings::kObjectiveTarget), double> &&
                      Sets<decltype(RunSettings::kObjectiveTarget), NoLimit>);
        static_assert(Sets<decltype(PresolveSettings::kReductionLimit), int> &&
                      Sets<decltype(PresolveSettings::kReductionLimit), NoLimit>);
        static_assert(Sets<Setting<Method>, Method>);
        static_assert(Sets<Setting<bool>, bool>);
        static_assert(Sets<Setting<std::int32_t>, int>);
        static_assert(Sets<Setting<std::optional<std::filesystem::path>>, const char*>);
        static_assert(Sets<Setting<std::optional<std::filesystem::path>>, std::filesystem::path>);
        static_assert(Sets<Setting<std::optional<std::filesystem::path>>, std::nullopt_t>);
        // A value of another type does not compile, a number of another type among them.
        static_assert(!Sets<Setting<Limit<std::int32_t>>, Method>);
        static_assert(!Sets<Setting<Limit<Seconds>>, double>);
        static_assert(!Sets<Setting<Limit<Seconds>>, int>);
        static_assert(!Sets<Setting<Limit<Seconds>>, bool>);
        static_assert(!Sets<Setting<Limit<std::int32_t>>, double>);
        static_assert(!Sets<Setting<Limit<std::int32_t>>, bool>);
        static_assert(!Sets<Setting<Limit<std::int32_t>>, std::int64_t>);
        static_assert(!Sets<Setting<Limit<std::int32_t>>, Seconds>);
        static_assert(!Sets<Setting<Limit<double>>, int>);
        static_assert(!Sets<Setting<Limit<double>>, bool>);
        static_assert(!Sets<decltype(RunSettings::kObjectiveTarget), int>);
        static_assert(!Sets<decltype(PresolveSettings::kReductionLimit), double>);
        static_assert(!Sets<Setting<bool>, int>);
        static_assert(!Sets<Setting<std::int32_t>, double>);
        static_assert(!Sets<Setting<Method>, OnOffChoose>);
        static_assert(!Sets<Setting<Method>, const char*>);
        static_assert(!Sets<Setting<Flags<IisStrategy>>, IisStrategy>);
        static_assert(!Sets<Setting<Flags<IisStrategy>>, std::int32_t>);
        static_assert(!Sets<Setting<SimplexStrategy>, std::int32_t>);
        static_assert(!Sets<decltype(SimplexSettings::kDualize), std::int32_t>);
        static_assert(!Sets<decltype(FirstOrderSettings::kRestart), std::int32_t>);
        // A setting whose option writes its value another way takes the value as every other setting of its type.
        static_assert(Sets<decltype(RunSettings::kObjectiveTarget), Limit<double>>);
        static_assert(Sets<decltype(PresolveSettings::kReductionLimit), Limit<std::int32_t>>);
        static_assert(Sets<decltype(SimplexSettings::kDualize), OnOffChoose>);
        static_assert(Sets<decltype(FirstOrderSettings::kRestart), bool>);
        // A braced list is a value of the setting's type.
        template<typename S>
        concept SetsEmptyBraces = requires(Model& model, const S& setting) { model.set(setting, {}); };
        template<typename S, typename E>
        concept SetsBracedOne = requires(Model& model, const S& setting) { model.set(setting, {E{}}); };

        static_assert(SetsBracedOne<Setting<Flags<IisStrategy>>, IisStrategy>);
        static_assert(SetsEmptyBraces<Setting<Flags<IisStrategy>>>);
        // An empty brace for the count of threads is no count, HiGHS's own choice, as `std::nullopt` is.
        static_assert(SetsEmptyBraces<decltype(RunSettings::kThreads)>);
        static_assert(SetsBracedOne<Setting<std::optional<std::filesystem::path>>, std::filesystem::path>);
        // For a number, an enum or a switch a braced list does not compile: `{1}` sets no switch, `{}` no value,
        // since a reader of `set(kOutput, {})` cannot tell which value it means.
        static_assert(!SetsBracedOne<Setting<std::int32_t>, std::int32_t>);
        static_assert(!SetsBracedOne<Setting<Method>, Method>);
        static_assert(!SetsBracedOne<Setting<double>, double>);
        static_assert(!SetsBracedOne<Setting<bool>, int>);
        static_assert(!SetsBracedOne<Setting<bool>, bool>);
        static_assert(!SetsEmptyBraces<Setting<bool>>);
        static_assert(!SetsEmptyBraces<Setting<Method>>);
        // A braced list of a class refuses what the class does: a limit with no value made from nothing, a number for
        // a limit, an integer for a set.
        static_assert(!SetsEmptyBraces<Setting<Limit<Seconds>>>);
        static_assert(!SetsBracedOne<Setting<Limit<Seconds>>, double>);
        static_assert(!SetsBracedOne<Setting<Flags<IisStrategy>>, std::int32_t>);
        // No option is set by its name.
        static_assert(!Sets<std::string_view, double>);
        static_assert(!Sets<const char*, Limit<Seconds>>);

        // A path for a log file of a test, in its temporary directory.
        std::filesystem::path log_path(const std::string_view name)
        {
            return std::filesystem::path(::testing::TempDir()) / name;
        }

        // The tests of the settings, run once per history.
        using ModelSettingsTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelSettingsTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelSettingsTest, AFreshModelHasTheDefaultsOfHighs)
        {
            const Model model = new_model();

            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::none());
            EXPECT_EQ(model.get(RunSettings::kThreads), std::nullopt);
            EXPECT_EQ(model.get(RunSettings::kRandomSeed), 0);
            EXPECT_EQ(model.get(RunSettings::kMethod), Method::kChoose);
            EXPECT_EQ(model.get(RunSettings::kPresolve), OnOffChoose::kChoose);
            EXPECT_EQ(model.get(RunSettings::kParallel), OnOffChoose::kChoose);
            EXPECT_EQ(model.get(RunSettings::kCrossover), OnOffChoose::kOn);
            EXPECT_FALSE(model.get(RunSettings::kSolveRelaxation));
            EXPECT_TRUE(model.get(RunSettings::kUseWarmStart));
            EXPECT_TRUE(model.get(LogSettings::kOutput));
            EXPECT_TRUE(model.get(LogSettings::kToConsole));
            EXPECT_EQ(model.get(LogSettings::kFile), std::nullopt);
            EXPECT_FALSE(model.get(LogSettings::kTimeless));
            EXPECT_TRUE(model.get(LogSettings::kGitHash));
            EXPECT_EQ(model.get(MipSettings::kNodeLimit), Limit<std::int32_t>::none());
        }

        TEST_P(ModelSettingsTest, AValueSetIsReadBack)
        {
            Model model = new_model();

            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{30.0}));
            model.set(RunSettings::kThreads, ThreadCount::of(3));
            model.set(RunSettings::kRandomSeed, 7);
            model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            model.set(RunSettings::kSolveRelaxation, true);
            model.set(LogSettings::kOutput, false);
            model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(100));

            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::at(Seconds{30.0}));
            EXPECT_EQ(model.get(RunSettings::kThreads), ThreadCount::of(3));
            EXPECT_EQ(model.get(RunSettings::kRandomSeed), 7);
            model.set(RunSettings::kThreads, {});
            EXPECT_EQ(model.get(RunSettings::kThreads), std::nullopt);
            EXPECT_EQ(model.get(RunSettings::kPresolve), OnOffChoose::kOff);
            EXPECT_TRUE(model.get(RunSettings::kSolveRelaxation));
            EXPECT_FALSE(model.get(LogSettings::kOutput));
            EXPECT_EQ(model.get(MipSettings::kNodeLimit), Limit<std::int32_t>::at(100));
        }

        TEST_P(ModelSettingsTest, ALimitWrittenAsItsValueOrAsNoLimitIsSetAndReadBack)
        {
            Model model = new_model();

            model.set(RunSettings::kTimeLimit, std::chrono::seconds{60});
            model.set(MipSettings::kNodeLimit, 1000);
            model.set(RunSettings::kObjectiveBound, 12.5);
            model.set(RunSettings::kObjectiveTarget, -4.5);
            model.set(PresolveSettings::kReductionLimit, 3);

            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::at(Seconds{60.0}));
            EXPECT_EQ(model.get(MipSettings::kNodeLimit), Limit<std::int32_t>::at(1000));
            EXPECT_EQ(model.get(RunSettings::kObjectiveBound), Limit<double>::at(12.5));
            EXPECT_EQ(model.get(RunSettings::kObjectiveTarget), Limit<double>::at(-4.5));
            EXPECT_EQ(model.get(PresolveSettings::kReductionLimit), Limit<std::int32_t>::at(3));
            model.set(RunSettings::kTimeLimit, std::chrono::milliseconds{1500});
            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::at(Seconds{1.5}));
            model.set(RunSettings::kTimeLimit, Seconds{0.5});
            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::at(Seconds{0.5}));

            model.set(RunSettings::kTimeLimit, kNoLimit);
            model.set(MipSettings::kNodeLimit, kNoLimit);
            model.set(RunSettings::kObjectiveBound, kNoLimit);
            model.set(RunSettings::kObjectiveTarget, kNoLimit);
            model.set(PresolveSettings::kReductionLimit, kNoLimit);

            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::none());
            EXPECT_EQ(model.get(MipSettings::kNodeLimit), Limit<std::int32_t>::none());
            EXPECT_EQ(model.get(RunSettings::kObjectiveBound), Limit<double>::none());
            EXPECT_EQ(model.get(RunSettings::kObjectiveTarget), Limit<double>::none());
            EXPECT_EQ(model.get(PresolveSettings::kReductionLimit), Limit<std::int32_t>::none());
        }

        TEST_P(ModelSettingsTest, AValueAnOptionWritesAnotherWayIsSetAndReadBack)
        {
            Model model = new_model();

            model.set(RunSettings::kObjectiveTarget, Limit<double>::at(-4.5));
            model.set(PresolveSettings::kReductionLimit, Limit<std::int32_t>::at(0));
            model.set(SimplexSettings::kDualize, OnOffChoose::kChoose);
            model.set(FirstOrderSettings::kRestart, false);

            EXPECT_EQ(model.get(RunSettings::kObjectiveTarget), Limit<double>::at(-4.5));
            EXPECT_EQ(model.get(PresolveSettings::kReductionLimit), Limit<std::int32_t>::at(0));
            EXPECT_EQ(model.get(SimplexSettings::kDualize), OnOffChoose::kChoose);
            EXPECT_FALSE(model.get(FirstOrderSettings::kRestart));
            model.set(RunSettings::kObjectiveTarget, Limit<double>::none());
            model.set(PresolveSettings::kReductionLimit, Limit<std::int32_t>::none());
            EXPECT_EQ(model.get(RunSettings::kObjectiveTarget), Limit<double>::none());
            EXPECT_EQ(model.get(PresolveSettings::kReductionLimit), Limit<std::int32_t>::none());
        }

        TEST_P(ModelSettingsTest, TheScaleExponentsAndTheRestartLimitAreSetAtTheEndsOfTheirRanges)
        {
            Model model = new_model();

            for (const std::int32_t exponent : {-511, 511})
            {
                model.set(RunSettings::kObjectiveScaleExponent, exponent);
                model.set(RunSettings::kBoundScaleExponent, exponent);
                EXPECT_EQ(model.get(RunSettings::kObjectiveScaleExponent), exponent);
                EXPECT_EQ(model.get(RunSettings::kBoundScaleExponent), exponent);
            }
            for (const std::int32_t limit : {1, 1073741823})
            {
                model.set(PresolveSettings::kRestartReductionLimit, Limit<std::int32_t>::at(limit));
                EXPECT_EQ(model.get(PresolveSettings::kRestartReductionLimit), Limit<std::int32_t>::at(limit));
            }
        }

        TEST_P(ModelSettingsTest, ABracedListIsASetOfFlags)
        {
            Model model = new_model();

            model.set(IisSettings::kStrategy, {IisStrategy::kFromLp, IisStrategy::kIrreducible});

            EXPECT_EQ(model.get(IisSettings::kStrategy),
                      (Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kIrreducible}));
        }

        TEST_P(ModelSettingsTest, AnEmptyPathIsNoLogFile)
        {
            Model model = new_model();

            model.set(LogSettings::kFile, std::filesystem::path());

            EXPECT_EQ(model.get(LogSettings::kFile), std::nullopt);
        }

        TEST_P(ModelSettingsTest, AnEnumOfCodesAndASetOfFlagsAreSetAndReadBack)
        {
            Model model = new_model();
            const Flags<IisStrategy> strategy{IisStrategy::kFromLp, IisStrategy::kIrreducible};

            model.set(SimplexSettings::kStrategy, SimplexStrategy::kPrimal);
            model.set(IisSettings::kStrategy, strategy);

            EXPECT_EQ(model.get(SimplexSettings::kStrategy), SimplexStrategy::kPrimal);
            EXPECT_EQ(model.get(IisSettings::kStrategy), strategy);
        }

        TEST_P(ModelSettingsTest, ALimitSetToNoneIsReadAsNone)
        {
            Model model = new_model();
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{1.0}));

            model.set(RunSettings::kTimeLimit, Limit<Seconds>::none());

            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::none());
        }

        TEST_P(ModelSettingsTest, EveryMethodIsSetAndReadBack)
        {
            Model model = new_model();

            for (const SettingWord<Method>& entry : setting_words(std::type_identity<Method>{}))
            {
                model.set(RunSettings::kMethod, entry.value);
                EXPECT_EQ(model.get(RunSettings::kMethod), entry.value) << entry.word;
            }
        }

        TEST_P(ModelSettingsTest, EveryChoiceIsSetAndReadBack)
        {
            Model model = new_model();

            for (const SettingWord<OnOffChoose>& entry : setting_words(std::type_identity<OnOffChoose>{}))
            {
                model.set(RunSettings::kParallel, entry.value);
                model.set(RunSettings::kCrossover, entry.value);
                EXPECT_EQ(model.get(RunSettings::kParallel), entry.value) << entry.word;
                EXPECT_EQ(model.get(RunSettings::kCrossover), entry.value) << entry.word;
            }
        }

        TEST_P(ModelSettingsTest, ALogFileIsSetReadAndTakenBack)
        {
            Model model = new_model();
            model.set(LogSettings::kToConsole, false);
            const std::filesystem::path path = log_path(file_name("hylix_model_settings_file"));

            model.set(LogSettings::kFile, path);
            EXPECT_EQ(model.get(LogSettings::kFile), path);

            model.set(LogSettings::kFile, std::nullopt);
            EXPECT_EQ(model.get(LogSettings::kFile), std::nullopt);
            std::filesystem::remove(path);
        }

        TEST_P(ModelSettingsTest, EachModelHasItsOwnValues)
        {
            Model first = new_model();
            const Model second = new_model();

            first.set(RunSettings::kRandomSeed, 11);

            EXPECT_EQ(first.get(RunSettings::kRandomSeed), 11);
            EXPECT_EQ(second.get(RunSettings::kRandomSeed), 0);
        }

        TEST_P(ModelSettingsTest, AResetGivesEverySettingItsDefault)
        {
            Model model = new_model();
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{2.0}));
            model.set(RunSettings::kThreads, ThreadCount::one());
            model.set(RunSettings::kMethod, Method::kSimplex);
            model.set(LogSettings::kToConsole, false);
            const std::filesystem::path path = log_path(file_name("hylix_model_settings_reset"));
            model.set(LogSettings::kFile, path);

            model.reset_settings();

            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::none());
            EXPECT_EQ(model.get(RunSettings::kThreads), std::nullopt);
            EXPECT_EQ(model.get(RunSettings::kMethod), Method::kChoose);
            EXPECT_TRUE(model.get(LogSettings::kToConsole));
            EXPECT_EQ(model.get(LogSettings::kFile), std::nullopt);
            std::filesystem::remove(path);
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of the settings, run once per history.
        using ModelSettingsDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelSettingsDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelSettingsDeathTest, AValueOutsideTheRangeOfItsRecordEndsTheProgram)
        {
            Model model = new_model();

            EXPECT_DEATH(model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{-1.0})),
                         "called `Model::set` with -1 for `time_limit`, outside its range \\[0, inf\\]");
            EXPECT_DEATH(model.set(RunSettings::kRandomSeed, -1),
                         "called `Model::set` with -1 for `random_seed`, outside its range \\[0, 2147483647\\]");
            EXPECT_DEATH(model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(-5)),
                         "called `Model::set` with -5 for `mip_max_nodes`, outside its range \\[0, 2147483647\\]");
            EXPECT_DEATH(model.set(ToleranceSettings::kPrimalFeasibility, 1e-11),
                         "called `Model::set` with 1e-11 for `primal_feasibility_tolerance`, outside its range "
                         "\\[1e-10, inf\\]");
            EXPECT_DEATH(model.set(MipSettings::kMinLoggingInterval, Seconds{-2.0}),
                         "called `Model::set` with -2 for `mip_min_logging_interval`, outside its range \\[0, inf\\]");
            EXPECT_DEATH(model.set(MipSettings::kHeuristicEffort, 1.5),
                         "called `Model::set` with 1.5 for `mip_heuristic_effort`, outside its range \\[0, 1\\]");
            EXPECT_DEATH(model.set(SimplexSettings::kMaxConcurrency, 9),
                         "called `Model::set` with 9 for `simplex_max_concurrency`, outside its range \\[1, 8\\]");
        }

        TEST_P(ModelSettingsDeathTest, ANanForANumberEndsTheProgram)
        {
            Model model = new_model();
            const double nan = std::numeric_limits<double>::quiet_NaN();

            EXPECT_DEATH(model.set(ToleranceSettings::kPrimalFeasibility, nan),
                         "called `Model::set` with nan for `primal_feasibility_tolerance`");
            EXPECT_DEATH(model.set(MipSettings::kRelativeGap, nan), "called `Model::set` with nan for `mip_rel_gap`");
            EXPECT_DEATH(model.set(MipSettings::kMinLoggingInterval, Seconds{nan}),
                         "called `Model::set` with nan for `mip_min_logging_interval`");
        }

        // HiGHS stops at an assertion of its own where a search past the light test has neither an elastic form to
        // solve nor a subsystem to reduce.
        TEST_P(ModelSettingsDeathTest, AStrategyOfASearchThatNeitherSearchesNorReducesEndsTheProgram)
        {
            Model model = new_model();

            EXPECT_DEATH(model.set(IisSettings::kStrategy, {IisStrategy::kColumnPriority}),
                         "called `Model::set` with \\{column_priority\\} for `iis_strategy`, which is not empty and "
                         "holds neither from_lp nor irreducible");
        }

        // A value-initialised enum of codes with no enumerator of 0 is no enumerator, and needs no cast. The check
        // of `set` refuses it before HiGHS, whose wrapper of IPX asserts against the code 0, is reached.
        TEST_P(ModelSettingsDeathTest, AValueOfAnEnumThatIsNoEnumeratorEndsTheProgram)
        {
            Model model = new_model();

            // The value of no enumerator is what is tested.
            const BarrierDualization no_dualization{}; // NOLINT(bugprone-invalid-enum-default-initialization)
            EXPECT_DEATH(model.set(BarrierSettings::kDualization, no_dualization),
                         "called `Model::set` with 0 for `ipx_dualize_strategy`, which is no enumerator of its enum");
            EXPECT_DEATH(model.set(SimplexSettings::kStrategy, static_cast<SimplexStrategy>(9)),
                         "called `Model::set` with 9 for `simplex_strategy`, which is no enumerator of its enum");
            EXPECT_DEATH(model.set(RunSettings::kMethod, static_cast<Method>(9)),
                         "called `Model::set` with 9 for `solver`, which is no enumerator of its enum");
        }

        // A set with a bit of no enumerator is refused where it is made.
        TEST_P(ModelSettingsDeathTest, ASetOfFlagsWithABitOfNoEnumeratorEndsTheProgram)
        {
            Model model = new_model();

            EXPECT_DEATH(model.set(IisSettings::kStrategy, {IisStrategy::kFromLp, static_cast<IisStrategy>(1)}),
                         "called `Flags::Flags` with 1, which is no enumerator of its enum");
        }

        // Each is refused by the check of `set`, before HiGHS is reached: a restart limit of 0, which HiGHS's tree
        // search asserts against, and one past half the largest count, which it would overflow.
        TEST_P(ModelSettingsDeathTest, ARestartLimitOutsideTheRangeItsDocGivesEndsTheProgram)
        {
            Model model = new_model();

            EXPECT_DEATH(model.set(PresolveSettings::kRestartReductionLimit, Limit<std::int32_t>::at(0)),
                         "called `Model::set` with at most 0 for `restart_presolve_reduction_limit`, outside its range "
                         "\\[1, 1073741823\\]");
            EXPECT_DEATH(model.set(PresolveSettings::kRestartReductionLimit, Limit<std::int32_t>::at(1073741824)),
                         "called `Model::set` with at most 1073741824 for `restart_presolve_reduction_limit`, outside "
                         "its range \\[1, 1073741823\\]");
        }

        // Each is refused by the check of `set`, before HiGHS is reached: a power of two outside the range would
        // leave a product of the two scales that is no normal `double`.
        TEST_P(ModelSettingsDeathTest, AScaleExponentOutsideTheRangeItsDocGivesEndsTheProgram)
        {
            Model model = new_model();

            EXPECT_DEATH(model.set(RunSettings::kObjectiveScaleExponent, -512),
                         "called `Model::set` with -512 for `user_objective_scale`, outside its range \\[-511, 511\\]");
            EXPECT_DEATH(model.set(RunSettings::kBoundScaleExponent, 512),
                         "called `Model::set` with 512 for `user_bound_scale`, outside its range \\[-511, 511\\]");
        }

        TEST_P(ModelSettingsDeathTest, ASettingOfAModelMovedFromEndsTheProgram)
        {
            Model model = new_model();
            const Model taken = std::move(model);

            // NOLINTBEGIN(bugprone-use-after-move): reading a moved-from model is what is tested.
            EXPECT_DEATH(model.set(RunSettings::kRandomSeed, 1), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(model.get(RunSettings::kRandomSeed)),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(model.reset_settings(), "called a member of a `Model` that was moved from");
            // NOLINTEND(bugprone-use-after-move)
        }
#endif

    } // namespace
} // namespace hylix
