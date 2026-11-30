// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's readers and writers of model files that `Model::read` and `Model::write` rest on, each
// fact pinned by a test that calls HiGHS itself: which formats a file name selects, what a failed read answers and
// leaves in the instance, what a read gives a model, what a writer does to the names of the model it writes, and what
// each format keeps of a model and what it loses. No test here uses the library.
//
// Every file a test writes stands under GoogleTest's temporary directory, which the build points at its own tree,
// under a name of the test's own, and is removed by the test. A malformed file is a few lines long; both readers end
// on one at the end of the file at the latest: the MPS reader reads a line per step of its loop and fails at the end
// of the file, and the LP reader is a parser of a grammar that throws at the first token it cannot take.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/io/HighsIO.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsModelUtils.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/model/HighsModel.h"
#include "highs/util/HighsInt.h"
#include "highs/util/HighsSparseMatrix.h"

#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        // The path of the file `name` under the temporary directory of the tests.
        std::string path_of(const std::string_view name)
        {
            return (std::filesystem::path(::testing::TempDir()) / name).string();
        }

        // Writes `text` into the file at `path`, replacing it.
        void write_text(const std::string& path, const std::string_view text)
        {
            std::ofstream file(path, std::ios::trunc);
            ASSERT_TRUE(file.is_open()) << "the test could not write " << path;
            file << text;
        }

        // Removes the file at `path`, where there is one.
        void remove_file(const std::string& path)
        {
            std::error_code error;
            std::filesystem::remove(path, error);
        }

        // A solver made quiet and bounded that holds one column, `x` within `[0, 1]`, so that a test can read whether a
        // call left it so.
        void make_holding_one_column(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(0, "x"), HighsStatus::kOk);
        }

        // Makes `highs` hold a model of every kind of row and variable a file keeps, each named:
        //
        //     maximise 2x + 3y - z + w + 3
        //     equal: x + y = 2
        //     upper: x - z <= 4
        //     lower: y + w >= -1
        //     ranged: 1 <= x + 2w <= 4
        //     x continuous in [0, 10]; y integer in [-2, 5]; z binary; w continuous and free
        void make_every_kind(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const std::vector<double> costs = {2.0, 3.0, -1.0, 1.0};
            const std::vector<double> lower = {0.0, -2.0, 0.0, -kHighsInf};
            const std::vector<double> upper = {10.0, 5.0, 1.0, kHighsInf};
            ASSERT_EQ(highs.addCols(4, costs.data(), lower.data(), upper.data(), 0, nullptr, nullptr, nullptr),
                      HighsStatus::kOk);
            const std::vector<HighsVarType> kinds = {
                HighsVarType::kContinuous,
                HighsVarType::kInteger,
                HighsVarType::kInteger,
                HighsVarType::kContinuous,
            };
            ASSERT_EQ(highs.changeColsIntegrality(0, 3, kinds.data()), HighsStatus::kOk);
            const std::vector<HighsInt> starts = {0, 2, 4, 6};
            const std::vector<HighsInt> columns = {0, 1, 0, 2, 1, 3, 0, 3};
            const std::vector<double> values = {1.0, 1.0, 1.0, -1.0, 1.0, 1.0, 1.0, 2.0};
            const std::vector<double> row_lower = {2.0, -kHighsInf, -1.0, 1.0};
            const std::vector<double> row_upper = {2.0, 4.0, kHighsInf, 4.0};
            ASSERT_EQ(
                highs.addRows(4, row_lower.data(), row_upper.data(), 8, starts.data(), columns.data(), values.data()),
                HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveOffset(3.0), HighsStatus::kOk);
            for (const auto& [column, name] :
                 {std::pair{0, "x"}, std::pair{1, "y"}, std::pair{2, "z"}, std::pair{3, "w"}})
            {
                ASSERT_EQ(highs.passColName(column, name), HighsStatus::kOk);
            }
            for (const auto& [row, name] :
                 {std::pair{0, "equal"}, std::pair{1, "upper"}, std::pair{2, "lower"}, std::pair{3, "ranged"}})
            {
                ASSERT_EQ(highs.passRowName(row, name), HighsStatus::kOk);
            }
        }

        // Writes the model of `written` to `path` and reads it into `read`, a solver made quiet and bounded.
        void round_trip(Highs& written, Highs& read, const std::string& path)
        {
            ASSERT_NE(written.writeModel(path), HighsStatus::kError);
            ASSERT_TRUE(testing::make_quiet_and_bounded(read, 1));
            ASSERT_NE(read.readModel(path), HighsStatus::kError);
            remove_file(path);
        }

        // Writes the model of `written` to `path`, reads it into a solver made quiet and bounded, and removes the file:
        // whether the read gives back the same model, name for name and value for value. A read HiGHS refuses gives
        // nothing back.
        bool reads_back_by_name(Highs& written, const std::string& path)
        {
            Highs read;
            if (!testing::make_quiet_and_bounded(read, 1) || written.writeModel(path) == HighsStatus::kError)
            {
                ADD_FAILURE() << "the test could not write " << path;
                return false;
            }
            const HighsStatus status = read.readModel(path);
            remove_file(path);
            if (status == HighsStatus::kError)
            {
                return false;
            }
            const HighsLp& got = read.getLp();
            const HighsLp& put = written.getLp();
            HighsSparseMatrix got_matrix = got.a_matrix_;
            HighsSparseMatrix put_matrix = put.a_matrix_;
            got_matrix.ensureColwise();
            put_matrix.ensureColwise();
            return got.num_col_ == put.num_col_ && got.num_row_ == put.num_row_ && got.col_names_ == put.col_names_ &&
                got.row_names_ == put.row_names_ && got.col_cost_ == put.col_cost_ &&
                got.col_lower_ == put.col_lower_ && got.col_upper_ == put.col_upper_ &&
                got.row_lower_ == put.row_lower_ && got.row_upper_ == put.row_upper_ &&
                got.integrality_ == put.integrality_ && got_matrix.start_ == put_matrix.start_ &&
                got_matrix.index_ == put_matrix.index_ && got_matrix.value_ == put_matrix.value_;
        }

        // A solver made quiet that holds one column of the name `column`, of cost 1 within `[0, 5]`, so that a writer
        // names it in the objective and at the start of a line of its bounds, and one row of the name `row` over it.
        void make_named(Highs& highs, const std::string& column, const std::string& row)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 5.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const HighsInt index = 0;
            const double value = 1.0;
            ASSERT_EQ(highs.addRow(-kHighsInf, 4.0, 1, &index, &value), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(0, column), HighsStatus::kOk);
            ASSERT_EQ(highs.passRowName(0, row), HighsStatus::kOk);
        }

        // Whether two models hold the same columns, rows, kinds, objective and names, read field by field.
        void expect_same_model(const HighsLp& read, const HighsLp& written)
        {
            EXPECT_EQ(read.num_col_, written.num_col_);
            EXPECT_EQ(read.num_row_, written.num_row_);
            EXPECT_EQ(read.sense_, written.sense_);
            EXPECT_EQ(read.offset_, written.offset_);
            EXPECT_EQ(read.col_cost_, written.col_cost_);
            EXPECT_EQ(read.col_lower_, written.col_lower_);
            EXPECT_EQ(read.col_upper_, written.col_upper_);
            EXPECT_EQ(read.row_lower_, written.row_lower_);
            EXPECT_EQ(read.row_upper_, written.row_upper_);
            EXPECT_EQ(read.integrality_, written.integrality_);
            EXPECT_EQ(read.col_names_, written.col_names_);
            EXPECT_EQ(read.row_names_, written.row_names_);
            HighsSparseMatrix read_matrix = read.a_matrix_;
            HighsSparseMatrix written_matrix = written.a_matrix_;
            read_matrix.ensureColwise();
            written_matrix.ensureColwise();
            EXPECT_EQ(read_matrix.start_, written_matrix.start_);
            EXPECT_EQ(read_matrix.index_, written_matrix.index_);
            EXPECT_EQ(read_matrix.value_, written_matrix.value_);
        }

        // The format of a file is chosen by the extension of its name, in any case: `mps` or `lp`, after the last
        // full stop of the whole name, a directory's included. Every other name, a compressed file's among them in a
        // build without zlib, is no format the readers and writers take (`getFileType`, `getFilereader`).
        TEST(HighsFileBehaviourTest, TheFormatOfAFileIsTheExtensionOfItsName)
        {
            EXPECT_EQ(getFileType("model.mps"), HighsFileType::kMps);
            EXPECT_EQ(getFileType("model.MPS"), HighsFileType::kMps);
            EXPECT_EQ(getFileType("model.lp"), HighsFileType::kLp);
            EXPECT_EQ(getFileType("model.Lp"), HighsFileType::kLp);
            EXPECT_EQ(getFileType("model.mps.gz"), HighsFileType::kMinimal);
            EXPECT_EQ(getFileType("model.txt"), HighsFileType::kMinimal);
            EXPECT_EQ(getFileType("model"), HighsFileType::kMinimal);
            EXPECT_EQ(getFileType("run.mps/model"), HighsFileType::kMinimal);
            EXPECT_EQ(getFileType("run/.mps"), HighsFileType::kMps);
        }

        // A read of a file that does not exist answers an error and leaves the model the solver held as it was.
        TEST(HighsFileBehaviourTest, AReadOfAFileThatDoesNotExistIsAnErrorAndChangesNothing)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_holding_one_column(highs));
            const std::string path = path_of("hylix_highs_file_missing.mps");
            remove_file(path);

            EXPECT_EQ(highs.readModel(path), HighsStatus::kError);

            EXPECT_EQ(highs.getNumCol(), 1);
            EXPECT_EQ(highs.getLp().col_names_, std::vector<std::string>{"x"});
        }

        // A read of a file of another extension, or of a compressed one, answers an error and changes nothing, though
        // the file holds a model in a format HiGHS reads.
        TEST(HighsFileBehaviourTest, AReadOfAnotherExtensionOrACompressedFileIsAnErrorAndChangesNothing)
        {
            for (const std::string_view name : {"hylix_highs_file_other.txt", "hylix_highs_file_other.lp.gz"})
            {
                SCOPED_TRACE(name);
                Highs highs;
                ASSERT_NO_FATAL_FAILURE(make_holding_one_column(highs));
                const std::string path = path_of(name);
                ASSERT_NO_FATAL_FAILURE(write_text(path, "min\n obj: y\nst\n c: y >= 1\nend\n"));

                EXPECT_EQ(highs.readModel(path), HighsStatus::kError);
                remove_file(path);

                EXPECT_EQ(highs.getNumCol(), 1);
            }
        }

        // A read of a malformed file answers an error and leaves the model the solver held as it was: the reader reads
        // into a model of its own, which is handed on only where it succeeds.
        TEST(HighsFileBehaviourTest, AReadOfAMalformedFileIsAnErrorAndChangesNothing)
        {
            for (const auto& [name, text] : {
                     std::pair{"hylix_highs_file_malformed.lp", "this is not a model\n"},
                     std::pair{"hylix_highs_file_malformed.mps", "this is not a model\n"},
                 })
            {
                SCOPED_TRACE(name);
                Highs highs;
                ASSERT_NO_FATAL_FAILURE(make_holding_one_column(highs));
                const std::string path = path_of(name);
                ASSERT_NO_FATAL_FAILURE(write_text(path, text));

                EXPECT_EQ(highs.readModel(path), HighsStatus::kError);
                remove_file(path);

                EXPECT_EQ(highs.getNumCol(), 1);
                EXPECT_EQ(highs.getLp().col_names_, std::vector<std::string>{"x"});
            }
        }

        // The MPS reader reads a value that is no number as 0, with no warning: such a file is no malformed one.
        TEST(HighsFileBehaviourTest, AnMpsValueThatIsNoNumberIsReadAsZero)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const std::string path = path_of("hylix_highs_file_no_number.mps");
            ASSERT_NO_FATAL_FAILURE(
                write_text(path, "NAME bad\nROWS\n N obj\n L c\nCOLUMNS\n x c many\nRHS\n rhs c 1\nENDATA\n"));

            EXPECT_EQ(highs.readModel(path), HighsStatus::kOk);
            remove_file(path);

            EXPECT_EQ(highs.getNumCol(), 1);
            EXPECT_EQ(highs.getNumNz(), 0);
        }

        // A file the reader takes but whose data HiGHS refuses, a coefficient at or beyond its large matrix value,
        // answers the same error as a malformed one, and empties the model: `passModel` clears what it held before it
        // checks what it is handed, and clears it again where the check fails.
        TEST(HighsFileBehaviourTest, AReadOfDataHighsRefusesIsAnErrorAndEmptiesTheModel)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_holding_one_column(highs));
            const std::string path = path_of("hylix_highs_file_refused.lp");
            ASSERT_NO_FATAL_FAILURE(write_text(path, "min\n obj: y\nst\n c: 1e16 y >= 1\nend\n"));

            EXPECT_EQ(highs.readModel(path), HighsStatus::kError);
            remove_file(path);

            EXPECT_EQ(highs.getNumCol(), 0);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        // A model read is named for its file, the extension and the directory left out, whatever name the file
        // holds; the settings of the solver are kept.
        TEST(HighsFileBehaviourTest, AModelReadIsNamedForItsFileAndTheSettingsAreKept)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("time_limit", 7.0), HighsStatus::kOk);
            const std::string path = path_of("hylix_highs_file_named.mps");
            ASSERT_NO_FATAL_FAILURE(
                write_text(path, "NAME diet\nROWS\n N obj\n L c\nCOLUMNS\n x obj 1 c 1\nRHS\n rhs c 4\nENDATA\n"));

            EXPECT_EQ(highs.readModel(path), HighsStatus::kOk);
            remove_file(path);

            EXPECT_EQ(highs.getLp().model_name_, "hylix_highs_file_named");
            EXPECT_EQ(highs.getOptions().time_limit, 7.0);
            EXPECT_FALSE(highs.getOptions().output_flag);
        }

        // An MPS file's columns and rows are read in the order the file declares them; an LP file's columns in the
        // order its text first names them, its objective first, and its rows in the order written.
        TEST(HighsFileBehaviourTest, AFilesElementsAreReadInTheOrderItGivesThem)
        {
            Highs mps;
            ASSERT_TRUE(testing::make_quiet_and_bounded(mps, 1));
            const std::string mps_path = path_of("hylix_highs_file_order.mps");
            ASSERT_NO_FATAL_FAILURE(
                write_text(mps_path,
                           "NAME order\nROWS\n N obj\n L second\n G first\nCOLUMNS\n b obj 1 first 1\n a second 1\n"
                           "RHS\n rhs second 4 first 1\nENDATA\n"));
            Highs lp;
            ASSERT_TRUE(testing::make_quiet_and_bounded(lp, 1));
            const std::string lp_path = path_of("hylix_highs_file_order.lp");
            ASSERT_NO_FATAL_FAILURE(write_text(lp_path,
                                               "min\n obj: 2 y + x\nst\n second: z + x <= 4\n first: z >= 1\n"
                                               "bounds\n w <= 3\nend\n"));

            EXPECT_EQ(mps.readModel(mps_path), HighsStatus::kOk);
            EXPECT_EQ(lp.readModel(lp_path), HighsStatus::kOk);
            remove_file(mps_path);
            remove_file(lp_path);

            EXPECT_THAT(mps.getLp().col_names_, ElementsAre("b", "a"));
            EXPECT_THAT(mps.getLp().row_names_, ElementsAre("second", "first"));
            EXPECT_THAT(lp.getLp().col_names_, ElementsAre("y", "x", "z", "w"));
            EXPECT_THAT(lp.getLp().row_names_, ElementsAre("second", "first"));
        }

        // That the writer names in the model it writes from is pinned in `highs_behaviour_test.cc`. Handed a
        // copy, `writeLocalModel` names the copy and leaves the solver's model, its names and the orientation of its
        // matrix as they were.
        TEST(HighsFileBehaviourTest, WritingACopyLeavesTheSolversModelAsItWas)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const HighsInt column = 0;
            const double value = 1.0;
            ASSERT_EQ(highs.addRow(0.0, 1.0, 1, &column, &value), HighsStatus::kOk);
            ASSERT_TRUE(highs.getLp().a_matrix_.isRowwise());
            const std::string path = path_of("hylix_highs_file_copy.lp");

            HighsModel copy = highs.getModel();
            EXPECT_EQ(highs.writeLocalModel(copy, path), HighsStatus::kWarning);
            remove_file(path);

            EXPECT_THAT(copy.lp_.col_names_, ElementsAre("c0"));
            EXPECT_THAT(copy.lp_.row_names_, ElementsAre("r0"));
            EXPECT_THAT(highs.getLp().col_names_, IsEmpty());
            EXPECT_THAT(highs.getLp().row_names_, IsEmpty());
            EXPECT_TRUE(highs.getLp().a_matrix_.isRowwise());
        }

        // The names a writer writes: `normaliseNames` keeps every name given where each kind's names are all fit for
        // the format and none is held twice, and names a blank one with the prefix `c_ekk` or `r_ekk` and a count.
        TEST(HighsFileBehaviourTest, NamesFitForTheFormatAreKeptAndABlankOneIsMadeUp)
        {
            HighsLp lp;
            lp.num_col_ = 3;
            lp.col_names_ = {"x", "", "z"};
            Highs quiet;
            ASSERT_TRUE(testing::make_quiet_and_bounded(quiet, 1));
            const HighsLogOptions& log_options = quiet.getOptions().log_options;

            EXPECT_EQ(normaliseNames(log_options, lp, HighsFileType::kMps), HighsStatus::kWarning);

            EXPECT_THAT(lp.col_names_, ElementsAre("x", "c_ekk0", "z"));
        }

        // A name with a space is written to an MPS file with an underscore for each space, the others kept.
        TEST(HighsFileBehaviourTest, ASpaceInANameIsWrittenToMpsAsAnUnderscore)
        {
            HighsLp lp;
            lp.num_col_ = 2;
            lp.col_names_ = {"x y", "z"};
            Highs quiet;
            ASSERT_TRUE(testing::make_quiet_and_bounded(quiet, 1));
            const HighsLogOptions& log_options = quiet.getOptions().log_options;

            EXPECT_EQ(normaliseNames(log_options, lp, HighsFileType::kMps), HighsStatus::kWarning);

            EXPECT_THAT(lp.col_names_, ElementsAre("x_y", "z"));
        }

        // A name the LP format does not take, as one with a space or a colon, makes the writer replace every name of
        // that kind, the fit ones among them, by `c` and a count from 0.
        TEST(HighsFileBehaviourTest, ANameUnfitForLpReplacesEveryNameOfItsKind)
        {
            HighsLp lp;
            lp.num_col_ = 3;
            lp.col_names_ = {"x", "y:z", "w"};
            Highs quiet;
            ASSERT_TRUE(testing::make_quiet_and_bounded(quiet, 1));
            const HighsLogOptions& log_options = quiet.getOptions().log_options;

            EXPECT_EQ(normaliseNames(log_options, lp, HighsFileType::kLp), HighsStatus::kWarning);

            EXPECT_THAT(lp.col_names_, ElementsAre("c0", "c1", "c2"));
        }

        // A name held twice makes the writer replace every name of that kind, in either format.
        TEST(HighsFileBehaviourTest, ANameHeldTwiceReplacesEveryNameOfItsKind)
        {
            for (const HighsFileType type : {HighsFileType::kMps, HighsFileType::kLp})
            {
                HighsLp lp;
                lp.num_row_ = 3;
                lp.row_names_ = {"a", "b", "a"};
                Highs quiet;
                ASSERT_TRUE(testing::make_quiet_and_bounded(quiet, 1));
                const HighsLogOptions& log_options = quiet.getOptions().log_options;

                EXPECT_EQ(normaliseNames(log_options, lp, type), HighsStatus::kWarning);

                EXPECT_THAT(lp.row_names_, ElementsAre("r0", "r1", "r2"));
            }
        }

        // A name that begins with a digit is fit for the LP writer, which writes it, but the LP reader takes no name
        // that begins with a digit, so the file it writes cannot be read back.
        TEST(HighsFileBehaviourTest, ANameThatBeginsWithADigitIsWrittenToLpButCannotBeReadBack)
        {
            Highs written;
            ASSERT_TRUE(testing::make_quiet_and_bounded(written, 1));
            ASSERT_EQ(written.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(written.passColName(0, "1x"), HighsStatus::kOk);
            const std::string path = path_of("hylix_highs_file_digit.lp");

            EXPECT_EQ(written.writeModel(path), HighsStatus::kOk);
            Highs read;
            ASSERT_TRUE(testing::make_quiet_and_bounded(read, 1));
            EXPECT_EQ(read.readModel(path), HighsStatus::kError);
            remove_file(path);
        }

        // A write to a directory that does not exist answers an error.
        TEST(HighsFileBehaviourTest, AWriteIntoAMissingDirectoryIsAnError)
        {
            for (const std::string_view name :
                 {"hylix_highs_file_missing/model.mps", "hylix_highs_file_missing/model.lp"})
            {
                Highs highs;
                ASSERT_NO_FATAL_FAILURE(make_holding_one_column(highs));

                EXPECT_EQ(highs.writeModel(path_of(name)), HighsStatus::kError);
            }
        }

        // An MPS file keeps every kind of row and variable, the objective's sense and constant, and the names: what
        // is read back is what was written, value for value, but the name of the model, which is its file's.
        TEST(HighsFileBehaviourTest, MpsKeepsEveryKindOfRowAndVariable)
        {
            Highs written;
            ASSERT_NO_FATAL_FAILURE(make_every_kind(written));
            Highs read;

            ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of("hylix_highs_file_every_kind.mps")));

            expect_same_model(read.getLp(), written.getLp());
            EXPECT_EQ(read.getLp().model_name_, "hylix_highs_file_every_kind");
        }

        // An MPS file drops a row with neither bound: the writer writes it as a row of the kind of the objective,
        // which the reader takes for one more objective and leaves out.
        TEST(HighsFileBehaviourTest, MpsDropsARowWithNoBound)
        {
            Highs written;
            ASSERT_NO_FATAL_FAILURE(make_every_kind(written));
            ASSERT_EQ(written.changeRowBounds(1, -kHighsInf, kHighsInf), HighsStatus::kOk);
            Highs read;

            ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of("hylix_highs_file_free_row.mps")));

            EXPECT_THAT(read.getLp().row_names_, ElementsAre("equal", "lower", "ranged"));
        }

        // An MPS file loses the kind of an integer variable with no cost, no entry and its bounds equal: it is written
        // outside the integer markers, and its bounds as `FX`, which says nothing of a kind, so it is read back
        // continuous. One whose bounds differ keeps its kind by the bound written, `BV`, `LI` or `UI`.
        TEST(HighsFileBehaviourTest, MpsLosesTheKindOfAFixedIntegerVariableWithNoCostAndNoEntry)
        {
            Highs written;
            ASSERT_TRUE(testing::make_quiet_and_bounded(written, 1));
            ASSERT_EQ(written.addCol(0.0, 5.0, 5.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(written.changeColIntegrality(0, HighsVarType::kInteger), HighsStatus::kOk);
            ASSERT_EQ(written.passColName(0, "lonely"), HighsStatus::kOk);
            Highs read;

            ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of("hylix_highs_file_lonely.mps")));

            ASSERT_EQ(read.getNumCol(), 1);
            EXPECT_EQ(read.getLp().col_lower_, std::vector<double>{5.0});
            EXPECT_EQ(read.getLp().col_upper_, std::vector<double>{5.0});
            EXPECT_THAT(read.getLp().integrality_, IsEmpty());
        }

        // An LP file keeps the objective, the kinds and the bounds, but writes a row with both bounds as two rows, one
        // of each, named for it with `lo` and `up`; leaves out a row with neither; and is read back with its columns in
        // the order its text first names them, those of a cost first.
        TEST(HighsFileBehaviourTest, LpSplitsARangedRowDropsAFreeOneAndReordersTheColumns)
        {
            Highs written;
            ASSERT_NO_FATAL_FAILURE(make_every_kind(written));
            ASSERT_EQ(written.changeColCost(0, 0.0), HighsStatus::kOk);
            ASSERT_EQ(written.changeRowBounds(1, -kHighsInf, kHighsInf), HighsStatus::kOk);
            Highs read;

            ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of("hylix_highs_file_every_kind.lp")));

            EXPECT_THAT(read.getLp().row_names_, ElementsAre("equal", "lower", "rangedlo", "rangedup"));
            EXPECT_THAT(read.getLp().col_names_, ElementsAre("y", "z", "w", "x"));
            EXPECT_EQ(read.getLp().offset_, 3.0);
            EXPECT_EQ(read.getLp().sense_, ObjSense::kMaximize);
        }

        // An LP file leaves out a variable with no cost, no entry and the default bounds of a continuous one.
        TEST(HighsFileBehaviourTest, LpDropsAVariableItHasNothingToSayOf)
        {
            Highs written;
            ASSERT_TRUE(testing::make_quiet_and_bounded(written, 1));
            ASSERT_EQ(written.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(written.addCol(0.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            Highs read;

            ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of("hylix_highs_file_silent.lp")));

            EXPECT_THAT(read.getLp().col_names_, ElementsAre("c0"));
        }

        // A model of no column and no row is written to either format and read back empty.
        TEST(HighsFileBehaviourTest, AnEmptyModelIsReadBackEmpty)
        {
            for (const std::string_view name : {"hylix_highs_file_empty.mps", "hylix_highs_file_empty.lp"})
            {
                SCOPED_TRACE(name);
                Highs written;
                ASSERT_TRUE(testing::make_quiet_and_bounded(written, 1));
                Highs read;

                ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of(name)));

                EXPECT_EQ(read.getNumCol(), 0);
                EXPECT_EQ(read.getNumRow(), 0);
            }
        }

        // The LP reader takes a section keyword for a section where it starts a line and no `:` follows it, as the
        // name of a column does in the lines of the bounds and of the kinds; the name of a row is followed by `:` and
        // is read as a name (`Parser::keywordAt`).
        TEST(HighsFileBehaviourTest, LpCannotReadBackAColumnNamedASectionKeyword)
        {
            for (const std::string name : {"end", "bounds", "General", "st", "bin", "semi", "MAX", "integer", "s.t."})
            {
                SCOPED_TRACE(name);
                Highs written;
                ASSERT_NO_FATAL_FAILURE(make_named(written, name, "r"));

                EXPECT_FALSE(reads_back_by_name(written, path_of("hylix_highs_file_keyword_column.lp")));
            }
            for (const std::string name : {"end", "bounds", "st", "obj", "free"})
            {
                SCOPED_TRACE(name);
                Highs written;
                ASSERT_NO_FATAL_FAILURE(make_named(written, "x", name));

                EXPECT_TRUE(reads_back_by_name(written, path_of("hylix_highs_file_keyword_row.lp")));
            }
        }

        // The LP reader reads a token that begins with a digit, or with a `.` and a digit, as a number, so no such
        // name is read back, of a column or of a row (`Lexer::lex`). It reads `inf` and `infinity` in any case as the
        // infinity where it expects a term or a bound, so a column of that name is not read back; a row of that name,
        // which `:` follows, is. The writer writes each.
        TEST(HighsFileBehaviourTest, LpCannotReadBackANameThatReadsAsANumber)
        {
            for (const std::string name : {"1x", ".5x"})
            {
                SCOPED_TRACE(name);
                Highs column;
                ASSERT_NO_FATAL_FAILURE(make_named(column, name, "r"));
                Highs row;
                ASSERT_NO_FATAL_FAILURE(make_named(row, "x", name));

                EXPECT_FALSE(reads_back_by_name(column, path_of("hylix_highs_file_number_column.lp")));
                EXPECT_FALSE(reads_back_by_name(row, path_of("hylix_highs_file_number_row.lp")));
            }
            for (const std::string name : {"inf", "Infinity"})
            {
                SCOPED_TRACE(name);
                Highs column;
                ASSERT_NO_FATAL_FAILURE(make_named(column, name, "r"));
                Highs row;
                ASSERT_NO_FATAL_FAILURE(make_named(row, "x", name));

                EXPECT_FALSE(reads_back_by_name(column, path_of("hylix_highs_file_infinite_column.lp")));
                EXPECT_TRUE(reads_back_by_name(row, path_of("hylix_highs_file_infinite_row.lp")));
            }
            Highs dotted;
            ASSERT_NO_FATAL_FAILURE(make_named(dotted, "e1", "x.5"));

            EXPECT_TRUE(reads_back_by_name(dotted, path_of("hylix_highs_file_dotted.lp")));
        }

        // The LP writer formats each token into a buffer of `LP_MAX_LINE_LENGTH` characters and cuts a longer one, so
        // a name far longer than `LP_MAX_NAME_LENGTH`, 255, is not read back; one of 255 is.
        TEST(HighsFileBehaviourTest, LpCannotReadBackANameLongerThanALine)
        {
            Highs longest;
            ASSERT_NO_FATAL_FAILURE(make_named(longest, std::string(255, 'x'), std::string(255, 'r')));
            Highs longer;
            ASSERT_NO_FATAL_FAILURE(make_named(longer, std::string(600, 'x'), "r"));

            EXPECT_TRUE(reads_back_by_name(longest, path_of("hylix_highs_file_longest.lp")));
            EXPECT_FALSE(reads_back_by_name(longer, path_of("hylix_highs_file_longer.lp")));
        }

        // A row with no entry is written to either format and read back with its bounds.
        TEST(HighsFileBehaviourTest, ARowWithNoEntryIsReadBack)
        {
            for (const std::string_view name : {"hylix_highs_file_empty_row.mps", "hylix_highs_file_empty_row.lp"})
            {
                SCOPED_TRACE(name);
                Highs written;
                ASSERT_NO_FATAL_FAILURE(make_named(written, "x", "r"));
                ASSERT_EQ(written.addRow(1.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
                ASSERT_EQ(written.passRowName(1, "empty"), HighsStatus::kOk);
                Highs read;

                ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of(name)));

                expect_same_model(read.getLp(), written.getLp());
            }
        }

        // The MPS reader trims each line and takes its first word for a section keyword where nothing follows it, but
        // `NAME`, `OBJSENSE`, `QSECTION`, `QCMATRIX` and `CSECTION` in any case whatever follows
        // (`HMpsFF::checkFirstWord`); a line of the columns begins with the name of its column, so a column named one
        // of these five is not read back as written. Every other keyword is read back as the name of a column.
        TEST(HighsFileBehaviourTest, MpsCannotReadBackAColumnNamedAKeywordThatTakesText)
        {
            for (const std::string name : {"NAME", "objsense", "QSECTION", "qcmatrix", "CSection"})
            {
                SCOPED_TRACE(name);
                Highs written;
                ASSERT_NO_FATAL_FAILURE(make_named(written, name, "r"));

                EXPECT_FALSE(reads_back_by_name(written, path_of("hylix_highs_file_keyword_column.mps")));
            }
            for (const std::string name : {"ROWS", "RHS", "ENDATA", "maxflow", "Minimum"})
            {
                SCOPED_TRACE(name);
                Highs written;
                ASSERT_NO_FATAL_FAILURE(make_named(written, name, "r"));

                EXPECT_TRUE(reads_back_by_name(written, path_of("hylix_highs_file_keyword_kept.mps")));
            }
        }

        // The MPS reader takes a line of the columns whose second word is `'MARKER'` for a marker of the integer
        // columns, so a row of that name is not read back (`HMpsFF::parseCols`).
        TEST(HighsFileBehaviourTest, MpsCannotReadBackARowNamedMarker)
        {
            Highs written;
            ASSERT_NO_FATAL_FAILURE(make_named(written, "x", "'MARKER'"));

            EXPECT_FALSE(reads_back_by_name(written, path_of("hylix_highs_file_marker.mps")));
        }

        // The MPS writer replaces a space in a name by `_` and keeps a tab, and the free reader splits a line at
        // spaces alone, so a name with a tab is read back.
        TEST(HighsFileBehaviourTest, MpsReadsBackANameWithATab)
        {
            Highs written;
            ASSERT_NO_FATAL_FAILURE(make_named(written, "a\tb", "r"));

            EXPECT_TRUE(reads_back_by_name(written, path_of("hylix_highs_file_tab.mps")));
        }

        // An MPS file loses the kind of an integer variable with no cost, no entry and neither bound: it is written
        // outside the integer markers and its bounds as `FR`, which says nothing of a kind.
        TEST(HighsFileBehaviourTest, MpsLosesTheKindOfAFreeIntegerVariableWithNoCostAndNoEntry)
        {
            Highs written;
            ASSERT_TRUE(testing::make_quiet_and_bounded(written, 1));
            ASSERT_EQ(written.addCol(0.0, -kHighsInf, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(written.changeColIntegrality(0, HighsVarType::kInteger), HighsStatus::kOk);
            ASSERT_EQ(written.passColName(0, "free"), HighsStatus::kOk);
            Highs read;

            ASSERT_NO_FATAL_FAILURE(round_trip(written, read, path_of("hylix_highs_file_free_integer.mps")));

            ASSERT_EQ(read.getNumCol(), 1);
            EXPECT_THAT(read.getLp().integrality_, IsEmpty());
        }

        // The MPS writer names the objective by the name the model holds for it, a model read from a file holds the
        // file's, and checks that name against the rows only where the model holds none (`findModelObjectiveName`);
        // a row of the objective's name is then not read back.
        TEST(HighsFileBehaviourTest, MpsLosesARowNamedAsTheObjectiveAModelReadHolds)
        {
            Highs written;
            ASSERT_TRUE(testing::make_quiet_and_bounded(written, 1));
            const std::string source = path_of("hylix_highs_file_objective_source.mps");
            ASSERT_NO_FATAL_FAILURE(
                write_text(source, "NAME named\nROWS\n N cost\n L c\nCOLUMNS\n x cost 1 c 1\nRHS\n rhs c 4\nENDATA\n"));
            ASSERT_EQ(written.readModel(source), HighsStatus::kOk);
            remove_file(source);
            ASSERT_EQ(written.getLp().objective_name_, "cost");
            ASSERT_EQ(written.passRowName(0, "cost"), HighsStatus::kOk);

            EXPECT_FALSE(reads_back_by_name(written, path_of("hylix_highs_file_objective.mps")));
        }

    } // namespace
} // namespace hylix
