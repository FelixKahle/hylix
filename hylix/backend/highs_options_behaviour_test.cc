// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's options that the typed settings rest on, each fact pinned by a test that calls HiGHS
// itself: what the `get…OptionValues` calls give for each of the four kinds of record, and what `setOptionValue`
// does with a value out of range, a word not among an option's, a NaN, or a value of another kind; and
// what a log file does through a solve, a reset of the options and the end of the solver; and what the
// typed settings rest on of single options: which words the options that pick a method take in this build, that the
// options of HiPO are taken where HiPO is left out, and the values some records take that their code does not serve.
// No test here uses the library.

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <system_error>

#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsOptions.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

namespace hylix
{
    namespace
    {

        // A solver that writes nothing to the console and solves on its calling thread alone.
        void make_quiet(Highs& highs)
        {
            ASSERT_EQ(highs.setOptionValue("log_to_console", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("threads", 1), HighsStatus::kOk);
        }

        TEST(HighsOptionsBehaviourTest, ABoolRecordGivesItsValueAndItsDefault)
        {
            const Highs highs;
            bool value = false;
            bool default_value = false;

            EXPECT_EQ(highs.getBoolOptionValues("output_flag", &value, &default_value), HighsStatus::kOk);

            EXPECT_TRUE(value);
            EXPECT_TRUE(default_value);
        }

        TEST(HighsOptionsBehaviourTest, AnIntRecordGivesItsValueLeastGreatestAndDefault)
        {
            const Highs highs;
            HighsInt value = 0;
            HighsInt least = 0;
            HighsInt greatest = 0;
            HighsInt default_value = 0;

            EXPECT_EQ(highs.getIntOptionValues("mip_max_nodes", &value, &least, &greatest, &default_value),
                      HighsStatus::kOk);

            EXPECT_EQ(value, kHighsIInf);
            EXPECT_EQ(least, 0);
            EXPECT_EQ(greatest, kHighsIInf);
            EXPECT_EQ(default_value, kHighsIInf);
        }

        TEST(HighsOptionsBehaviourTest, ADoubleRecordGivesItsValueLeastGreatestAndDefault)
        {
            const Highs highs;
            double value = 0.0;
            double least = 0.0;
            double greatest = 0.0;
            double default_value = 0.0;

            EXPECT_EQ(highs.getDoubleOptionValues("time_limit", &value, &least, &greatest, &default_value),
                      HighsStatus::kOk);

            EXPECT_EQ(value, kHighsInf);
            EXPECT_EQ(least, 0.0);
            EXPECT_EQ(greatest, kHighsInf);
            EXPECT_EQ(default_value, kHighsInf);
        }

        TEST(HighsOptionsBehaviourTest, AStringRecordGivesItsValueAndItsDefault)
        {
            const Highs highs;
            std::string value;
            std::string default_value;

            EXPECT_EQ(highs.getStringOptionValues("solver", &value, &default_value), HighsStatus::kOk);

            EXPECT_EQ(value, "choose");
            EXPECT_EQ(default_value, "choose");
        }

        TEST(HighsOptionsBehaviourTest, AskingARecordAsAnotherKindIsRefused)
        {
            const Highs highs;
            HighsInt value = 0;

            EXPECT_EQ(highs.getIntOptionValues("output_flag", &value), HighsStatus::kError);
        }

        TEST(HighsOptionsBehaviourTest, EachRecordHasOneOfTheFourKinds)
        {
            const Highs highs;
            const HighsInt count = highs.getNumOptions();
            ASSERT_GT(count, 100);

            for (HighsInt index = 0; index < count; ++index)
            {
                std::string name;
                ASSERT_EQ(highs.getOptionName(index, &name), HighsStatus::kOk);
                HighsOptionType type = HighsOptionType::kBool;
                EXPECT_EQ(highs.getOptionType(name, &type), HighsStatus::kOk) << name;
            }
        }

        // HiGHS's count of options covers the options it calls user settable: the records before the first advanced
        // one. `getOptionName` names every record, past that count too, and the advanced ones, `solve_relaxation`
        // among them, are set and read by name all the same; so a walk of every option reads the records.
        TEST(HighsOptionsBehaviourTest, TheCountOfOptionsLeavesOutTheAdvancedOnesThatCanBeSetAllTheSame)
        {
            Highs highs;
            make_quiet(highs);
            const HighsInt count = highs.getNumOptions();
            const auto records = static_cast<HighsInt>(highs.getOptions().records.size());

            EXPECT_LT(count, records);
            std::string name;
            EXPECT_EQ(highs.getOptionName(count - 1, &name), HighsStatus::kOk);
            EXPECT_EQ(name, "blend_multi_objectives");
            EXPECT_EQ(highs.getOptionName(count, &name), HighsStatus::kOk);
            EXPECT_EQ(name, "log_dev_level");
            EXPECT_EQ(highs.getOptionName(records, &name), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("solve_relaxation", true), HighsStatus::kOk);
            EXPECT_TRUE(highs.getOptions().solve_relaxation);
        }

        TEST(HighsOptionsBehaviourTest, AValueBelowOrAboveTheRangeIsRefusedAndChangesNothing)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("time_limit", -1.0), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("mip_report_level", 3), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("random_seed", -1), HighsStatus::kError);

            EXPECT_EQ(highs.getOptions().time_limit, kHighsInf);
            EXPECT_EQ(highs.getOptions().mip_report_level, 1);
            EXPECT_EQ(highs.getOptions().random_seed, 0);
        }

        TEST(HighsOptionsBehaviourTest, TheLeastAndTheGreatestValueAreAccepted)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("time_limit", 0.0), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("mip_report_level", 2), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("random_seed", kHighsIInf), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().time_limit, 0.0);
            EXPECT_EQ(highs.getOptions().mip_report_level, 2);
            EXPECT_EQ(highs.getOptions().random_seed, kHighsIInf);
        }

        TEST(HighsOptionsBehaviourTest, AWordNotAmongAnOptionsWordsIsRefusedAndChangesNothing)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("solver", "bogus"), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("parallel", "maybe"), HighsStatus::kError);

            EXPECT_EQ(highs.getOptions().solver, "choose");
            EXPECT_EQ(highs.getOptions().parallel, "choose");
        }

        // The build leaves HiPO out, so its word is refused.
        TEST(HighsOptionsBehaviourTest, TheWordOfTheMethodLeftOutOfTheBuildIsRefused)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("solver", "hipo"), HighsStatus::kError);
        }

        // Every word the typed settings lend is accepted.
        TEST(HighsOptionsBehaviourTest, TheWordsOfTheMethodAndOfTheChoicesAreAccepted)
        {
            Highs highs;
            make_quiet(highs);

            for (const char* const word : {"choose", "simplex", "ipm", "ipx", "pdlp", "hipdlp"})
            {
                EXPECT_EQ(highs.setOptionValue("solver", word), HighsStatus::kOk) << word;
                EXPECT_EQ(highs.getOptions().solver, word);
            }
            for (const char* const option : {"presolve", "parallel", "run_crossover"})
            {
                for (const char* const word : {"off", "choose", "on"})
                {
                    EXPECT_EQ(highs.setOptionValue(option, word), HighsStatus::kOk) << option << " " << word;
                }
            }
        }

        // The build leaves HiPO out, so no option that picks a method takes its word: no run of this build reads an
        // option of HiPO.
        TEST(HighsOptionsBehaviourTest, NoOptionThatPicksAMethodTakesTheWordOfHipo)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("mip_lp_solver", "hipo"), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("mip_ipm_solver", "hipo"), HighsStatus::kError);
        }

        // HiGHS takes a value of each option of HiPO all the same, and keeps it.
        TEST(HighsOptionsBehaviourTest, TheOptionsOfHipoAreTakenWhereHipoIsLeftOut)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("hipo_system", "normaleq"), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_parallel_type", "tree"), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_ordering", "amd"), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_factor", "uplooking"), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_parallel_force", 1), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_parallel_forbid", 1), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_block_size", 64), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("hipo_serial_blas", false), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().hipo_system, "normaleq");
            EXPECT_EQ(highs.getOptions().hipo_block_size, 64);
        }

        // Every word `RelaxationMethod` lends is taken by `mip_lp_solver`, and every word of `mip_ipm_solver` this
        // build takes picks IPX alike.
        TEST(HighsOptionsBehaviourTest, TheWordsOfTheMethodsOfTheTreeSearchAreAccepted)
        {
            Highs highs;
            make_quiet(highs);

            for (const char* const word : {"choose", "simplex", "ipm", "ipx"})
            {
                EXPECT_EQ(highs.setOptionValue("mip_lp_solver", word), HighsStatus::kOk) << word;
            }
            for (const char* const word : {"choose", "ipm", "ipx"})
            {
                EXPECT_EQ(highs.setOptionValue("mip_ipm_solver", word), HighsStatus::kOk) << word;
            }
            EXPECT_EQ(highs.setOptionValue("mip_lp_solver", "pdlp"), HighsStatus::kError);
        }

        // `presolve` takes a fourth word, `mip`, which no code of HiGHS compares with: it presolves as `on` does.
        TEST(HighsOptionsBehaviourTest, PresolveTakesTheWordMipBeside)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("presolve", "mip"), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().presolve, "mip");
        }

        // The strategy of iCrash is a word HiGHS checks only when a run starts: any word is taken.
        TEST(HighsOptionsBehaviourTest, TheStrategyOfICrashTakesAnyWord)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("icrash_strategy", "bogus"), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().icrash_strategy, "bogus");
        }

        // The record of `restart_presolve_reduction_limit` takes 0, which the tree search asserts it never holds.
        TEST(HighsOptionsBehaviourTest, TheRecordOfTheRestartReductionLimitTakesZero)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("restart_presolve_reduction_limit", 0), HighsStatus::kOk);
        }

        // A string is trimmed of spaces and turned to lower case before it is checked.
        TEST(HighsOptionsBehaviourTest, AWordIsTrimmedAndLoweredBeforeItIsChecked)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("solver", " SIMPLEX "), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().solver, "simplex");
        }

        // HiGHS checks a double against its range alone, and no comparison with a NaN holds: a NaN is accepted and
        // kept.
        TEST(HighsOptionsBehaviourTest, ANanIsAcceptedAndKept)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("time_limit", std::numeric_limits<double>::quiet_NaN()), HighsStatus::kOk);

            EXPECT_TRUE(std::isnan(highs.getOptions().time_limit));
        }

        TEST(HighsOptionsBehaviourTest, AValueOfAnotherKindIsRefusedButAnIntegerForADouble)
        {
            Highs highs;
            make_quiet(highs);

            EXPECT_EQ(highs.setOptionValue("output_flag", HighsInt{1}), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("mip_max_nodes", 2.0), HighsStatus::kError);
            EXPECT_EQ(highs.setOptionValue("time_limit", HighsInt{7}), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().time_limit, 7.0);
        }

        TEST(HighsOptionsBehaviourTest, AResetGivesEveryOptionItsDefault)
        {
            Highs highs;
            make_quiet(highs);
            ASSERT_EQ(highs.setOptionValue("time_limit", 3.0), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("solver", "ipm"), HighsStatus::kOk);

            EXPECT_EQ(highs.resetOptions(), HighsStatus::kOk);

            EXPECT_EQ(highs.getOptions().time_limit, kHighsInf);
            EXPECT_EQ(highs.getOptions().solver, "choose");
            EXPECT_TRUE(highs.getOptions().log_to_console);
        }

        // The size of the file at `path`, 0 where there is none.
        std::uintmax_t size_of(const std::filesystem::path& path)
        {
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(path, error);
            return error ? 0 : size;
        }

        // Makes `highs` hold maximise x + 2y within x + y <= 4, 0 <= x <= 3, 0 <= y <= 2.5, and x integer.
        void make_small_mip(Highs& highs)
        {
            ASSERT_EQ(highs.setOptionValue("time_limit", 10.0), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("mip_max_nodes", 1000), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 0.0, 3.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(2.0, 0.0, 2.5, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.changeColIntegrality(0, HighsVarType::kInteger), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {1.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 4.0, 2, columns.data(), coefficients.data()), HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
        }

        // A log file set, a solve of a model with an integer column, and the solver's end. HiGHS writes
        // the log to the file and closes it when the solver ends; under AddressSanitizer nothing is freed twice.
        TEST(HighsOptionsBehaviourTest, ALogFileIsWrittenThroughASolveAndClosedWithTheSolver)
        {
            const std::filesystem::path path =
                std::filesystem::path(::testing::TempDir()) / "hylix_highs_options_behaviour_log.txt";
            std::filesystem::remove(path);
            {
                Highs highs;
                make_quiet(highs);
                make_small_mip(highs);
                ASSERT_EQ(highs.setOptionValue("log_file", path.string()), HighsStatus::kOk);

                EXPECT_EQ(highs.run(), HighsStatus::kOk);
                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_EQ(highs.run(), HighsStatus::kOk);
            }

            EXPECT_GT(size_of(path), 0);
            std::filesystem::remove(path);
        }

        // A reset of the options gives `log_file` its default, the empty name, and leaves the file open: what is
        // logged after it still goes to the file.
        TEST(HighsOptionsBehaviourTest, AResetLeavesTheLogFileOpen)
        {
            const std::filesystem::path path =
                std::filesystem::path(::testing::TempDir()) / "hylix_highs_options_behaviour_reset.txt";
            std::filesystem::remove(path);
            {
                Highs highs;
                make_quiet(highs);
                make_small_mip(highs);
                ASSERT_EQ(highs.setOptionValue("log_file", path.string()), HighsStatus::kOk);
                ASSERT_EQ(highs.run(), HighsStatus::kOk);
                const std::uintmax_t before = size_of(path);

                ASSERT_EQ(highs.resetOptions(), HighsStatus::kOk);
                make_quiet(highs);

                EXPECT_EQ(highs.getOptions().log_file, "");
                ASSERT_EQ(highs.run(), HighsStatus::kOk);
                EXPECT_GT(size_of(path), before);
            }
            std::filesystem::remove(path);
        }

        // Setting `log_file` to the empty name closes the file: nothing is logged to it after.
        TEST(HighsOptionsBehaviourTest, SettingTheEmptyLogFileClosesTheFile)
        {
            const std::filesystem::path path =
                std::filesystem::path(::testing::TempDir()) / "hylix_highs_options_behaviour_close.txt";
            std::filesystem::remove(path);
            {
                Highs highs;
                make_quiet(highs);
                make_small_mip(highs);
                ASSERT_EQ(highs.setOptionValue("log_file", path.string()), HighsStatus::kOk);
                ASSERT_EQ(highs.run(), HighsStatus::kOk);
                const std::uintmax_t before = size_of(path);

                ASSERT_EQ(highs.setOptionValue("log_file", ""), HighsStatus::kOk);
                ASSERT_EQ(highs.run(), HighsStatus::kOk);

                EXPECT_EQ(size_of(path), before);
            }
            std::filesystem::remove(path);
        }

    } // namespace
} // namespace hylix
