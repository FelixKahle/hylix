// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A model's files: `Model::write`, which leaves the model as it was, and `static Model::read`, whose model has ids
// `0` to `n - 1` in the file's order; a round trip through each format this build reads and writes, read back through
// HiGHS directly; and every refusal of a read and of a write, each the case it says. Each test of a model runs on a
// fresh model and on one that added and removed elements first (`testing::ModelHistory`).
//
// Every file a test writes stands under GoogleTest's temporary directory, which the build points at its own tree,
// under a name of the test's own and its history's, and is removed by the test. A malformed file is a line long.

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/file_error.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/events.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/run.h"
#include "hylix/testing/highs_model.h"
#include "hylix/testing/model_history.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;
        using ::testing::HasSubstr;

        // The tests of a model's files, run once per history.
        using ModelFileTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelFileTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        // The path of the file `stem` with the extension `extension` under the temporary directory of the tests, of
        // the history `history`.
        std::filesystem::path path_of(const std::string_view stem, const testing::ModelHistory history,
                                      const std::string_view extension)
        {
            return std::filesystem::path(::testing::TempDir()) /
                absl::StrCat(stem, history == testing::ModelHistory::kFresh ? "_fresh" : "_after_removals", ".",
                             extension);
        }

        // Writes `text` into the file at `path`, replacing it.
        void write_text(const std::filesystem::path& path, const std::string_view text)
        {
            std::ofstream file(path, std::ios::trunc);
            ASSERT_TRUE(file.is_open()) << "the test could not write " << path;
            file << text;
        }

        // Whether a file stands at `path`.
        bool file_exists(const std::filesystem::path& path)
        {
            std::error_code error;
            return std::filesystem::exists(path, error);
        }

        // Removes the file at `path`, where there is one.
        void remove_file(const std::filesystem::path& path)
        {
            std::error_code error;
            std::filesystem::remove(path, error);
        }

        // The model `testing::highs_model_of` reads, with its name left out and the names of its elements dropped
        // where `with_names` is false.
        testing::HighsModel held_without_name(const Model& model, const bool with_names = true)
        {
            testing::HighsModel held = testing::highs_model_of(model);
            held.name = std::nullopt;
            if (!with_names)
            {
                for (testing::HighsColumn& column : held.columns)
                {
                    column.name = std::nullopt;
                }
                for (testing::HighsRow& row : held.rows)
                {
                    row.name = std::nullopt;
                }
            }
            return held;
        }

        // Builds on `model` every kind of variable and of row the two formats keep, each named where `named`:
        //
        //     maximise 2x + 3y - z + w + 3
        //     equal: x + y = 2
        //     upper: x - z <= 4
        //     lower: y + w >= -1
        //     x continuous in [0, 10]; y integer in [-2, 5]; z binary; w continuous and free
        //
        // and, where `ranged`, `ranged: 1 <= x + 2w <= 4`, which the LP format writes as two rows. Every variable
        // has a cost, so that an LP file names each first in its objective, in the order of the columns.
        void build_every_kind(Model& model, const bool named, const bool ranged)
        {
            const auto name = [named](const std::string_view text)
            {
                return named ? std::optional<std::string_view>(text) : std::nullopt;
            };
            const Variable x =
                model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 10.0), .objective = 2.0}, name("x"));
            const Variable y = model.add_variable(
                VariableSpec{.bounds = Bounds::between(-2.0, 5.0), .type = VariableType::kInteger, .objective = 3.0},
                name("y"));
            const BinaryVariable z = model.add_binary(name("z"));
            model.set_objective_coefficient(z, -1.0);
            const Variable w = model.add_variable(VariableSpec{.bounds = Bounds::free(), .objective = 1.0}, name("w"));
            model.add_constraint(x + y == 2, name("equal"));
            model.add_constraint(x - z <= 4, name("upper"));
            model.add_constraint(y + w >= -1, name("lower"));
            if (ranged)
            {
                model.add_constraint(1 <= x + 2 * w <= 4, name("ranged"));
            }
            model.set_objective_offset(3.0);
            model.set_objective_sense(ObjectiveSense::kMaximize);
        }

        // Reads the model at `path`, which must be read.
        std::optional<Model> read_back(const std::filesystem::path& path)
        {
            std::expected<Model, ReadError> read = Model::read(path);
            EXPECT_TRUE(read.has_value()) << (read.has_value() ? std::string() : absl::StrCat(read.error()));
            if (!read.has_value())
            {
                return std::nullopt;
            }
            return std::move(*read);
        }

        // The id of the variable of the name `name` in `model`; absent where none has it.
        std::optional<VariableId> id_of_name(const Model& model, const std::string_view name)
        {
            const std::optional<Variable> found = model.find_variable(name);
            if (!found.has_value())
            {
                return std::nullopt;
            }
            return found->id();
        }

        TEST_P(ModelFileTest, AModelOfNamesIsReadBackAsItWasWrittenInEitherFormat)
        {
            for (const auto& [extension, ranged] : {std::pair{"mps", true}, std::pair{"lp", false}})
            {
                SCOPED_TRACE(extension);
                Model model = new_model("written");
                build_every_kind(model, true, ranged);
                const std::filesystem::path path = path_of("hylix_model_file_named", GetParam(), extension);

                ASSERT_TRUE(model.write(path).has_value());
                const std::optional<Model> read = read_back(path);
                remove_file(path);

                if (!read.has_value())
                {
                    FAIL() << "`read` should be present";
                }
                EXPECT_EQ(held_without_name(*read), held_without_name(model));
                EXPECT_EQ(read->name(),
                          absl::StrCat("hylix_model_file_named_",
                                       GetParam() == testing::ModelHistory::kFresh ? "fresh" : "after_removals"));
            }
        }

        TEST_P(ModelFileTest, AModelWithoutNamesIsReadBackWithTheNamesHighsMadeUp)
        {
            for (const std::string_view extension : {"mps", "lp"})
            {
                SCOPED_TRACE(extension);
                Model model = new_model();
                build_every_kind(model, false, false);
                const std::filesystem::path path = path_of("hylix_model_file_unnamed", GetParam(), extension);

                ASSERT_TRUE(model.write(path).has_value());
                const std::optional<Model> read = read_back(path);
                remove_file(path);

                if (!read.has_value())
                {
                    FAIL() << "`read` should be present";
                }
                EXPECT_EQ(held_without_name(*read, false), held_without_name(model, false));
                EXPECT_EQ(read->name(Variable(VariableId{0})), "c0");
                EXPECT_EQ(read->name(ConstraintId{2}), "r2");
            }
        }

        TEST_P(ModelFileTest, AnEmptyModelIsReadBackEmpty)
        {
            for (const std::string_view extension : {"mps", "lp"})
            {
                SCOPED_TRACE(extension);
                const Model model = new_model();
                const std::filesystem::path path = path_of("hylix_model_file_empty", GetParam(), extension);

                ASSERT_TRUE(model.write(path).has_value());
                const std::optional<Model> read = read_back(path);
                remove_file(path);

                if (!read.has_value())
                {
                    FAIL() << "`read` should be present";
                }
                EXPECT_EQ(read->variable_count(), std::size_t{0});
                EXPECT_EQ(read->constraint_count(), std::size_t{0});
            }
        }

        TEST_P(ModelFileTest, AWriteLeavesTheModelAsItWas)
        {
            for (const std::string_view extension : {"mps", "lp"})
            {
                SCOPED_TRACE(extension);
                Model model = new_model();
                build_every_kind(model, false, false);
                model.set_name(model.constraints()[0], "named");
                const testing::HighsModel before = testing::highs_model_of(model);
                const std::filesystem::path path = path_of("hylix_model_file_unchanged", GetParam(), extension);

                ASSERT_TRUE(model.write(path).has_value());
                remove_file(path);

                EXPECT_EQ(testing::highs_model_of(model), before);
                EXPECT_EQ(model.name(Variable(variable_id(0))), std::nullopt);
                EXPECT_EQ(model.name(constraint_id(0)), "named");
                EXPECT_EQ(model.name(constraint_id(1)), std::nullopt);
            }
        }

        TEST_P(ModelFileTest, AModelReadHasTheIdsZeroOnInTheFilesOrder)
        {
            const std::filesystem::path path = path_of("hylix_model_file_order", GetParam(), "lp");
            ASSERT_NO_FATAL_FAILURE(
                write_text(path, "min\n obj: 2 y + x\nst\n second: z + x <= 4\n first: z >= 1\nend\n"));

            const std::optional<Model> read = read_back(path);
            remove_file(path);

            if (!read.has_value())
            {
                FAIL() << "`read` should be present";
            }
            std::vector<VariableId> ids;
            for (const Variable variable : read->variables())
            {
                ids.push_back(variable.id());
            }
            EXPECT_THAT(ids, ElementsAre(VariableId{0}, VariableId{1}, VariableId{2}));
            EXPECT_EQ(id_of_name(*read, "y"), VariableId{0});
            EXPECT_EQ(id_of_name(*read, "x"), VariableId{1});
            EXPECT_EQ(id_of_name(*read, "z"), VariableId{2});
            EXPECT_EQ(read->find_constraint("second"), ConstraintId{0});
            EXPECT_EQ(read->find_constraint("first"), ConstraintId{1});
            EXPECT_EQ(read->objective_coefficient(Variable(VariableId{0})), 2.0);
        }

        TEST_P(ModelFileTest, AModelReadIsEditedAndAddedToAsAnyOther)
        {
            const std::filesystem::path path = path_of("hylix_model_file_edited", GetParam(), "mps");
            ASSERT_NO_FATAL_FAILURE(write_text(
                path, "NAME edited\nROWS\n N obj\n L cap\nCOLUMNS\n x obj 1 cap 1\nRHS\n rhs cap 4\nENDATA\n"));

            std::optional<Model> read = read_back(path);
            remove_file(path);

            if (!read.has_value())
            {
                FAIL() << "`read` should be present";
            }
            const Variable x = Variable(VariableId{0});
            const Variable y = read->add_variable(VariableSpec{}, "y");
            EXPECT_EQ(y.id(), VariableId{1});
            EXPECT_EQ(read->add_constraint(x + y <= 2, "both"), ConstraintId{1});
            EXPECT_EQ(read->bounds(ConstraintId{0}), Bounds::at_most(4.0));
            EXPECT_EQ(read->describe(x + y <= 2), "x + y <= 2");
        }

        TEST_P(ModelFileTest, AReadOfNoFileIsRefusedAsNoSuchFile)
        {
            const std::filesystem::path missing = path_of("hylix_model_file_missing", GetParam(), "mps");
            remove_file(missing);
            const std::filesystem::path directory = path_of("hylix_model_file_directory", GetParam(), "lp");
            std::error_code error;
            std::filesystem::create_directory(directory, error);

            const std::expected<Model, ReadError> of_missing = Model::read(missing);
            const std::expected<Model, ReadError> of_directory = Model::read(directory);
            std::filesystem::remove(directory, error);

            ASSERT_FALSE(of_missing.has_value());
            EXPECT_EQ(of_missing.error().failure, ReadFailure::kNoSuchFile);
            EXPECT_EQ(of_missing.error().text, absl::StrCat("there is no file at `", missing.string(), "`"));
            ASSERT_FALSE(of_directory.has_value());
            EXPECT_EQ(of_directory.error().failure, ReadFailure::kNoSuchFile);
        }

        TEST_P(ModelFileTest, AReadOfAFormatHighsDoesNotReadIsRefusedSo)
        {
            for (const std::string_view extension : {"txt", "lp.gz"})
            {
                SCOPED_TRACE(extension);
                const std::filesystem::path path = path_of("hylix_model_file_other", GetParam(), extension);
                ASSERT_NO_FATAL_FAILURE(write_text(path, "min\n obj: y\nst\n c: y >= 1\nend\n"));

                const std::expected<Model, ReadError> read = Model::read(path);
                remove_file(path);

                ASSERT_FALSE(read.has_value());
                EXPECT_EQ(read.error().failure, ReadFailure::kFormatNotRead);
                EXPECT_THAT(read.error().text, HasSubstr(path.string()));
            }
        }

        TEST_P(ModelFileTest, AReadOfAMalformedFileOrOfDataHighsRefusesIsRefusedAsMalformed)
        {
            for (const auto& [extension, text] : {
                     std::pair{"lp", "this is not a model\n"},
                     std::pair{"mps", "this is not a model\n"},
                     std::pair{"lp", "min\n obj: y\nst\n c: 1e16 y >= 1\nend\n"},
                 })
            {
                SCOPED_TRACE(text);
                const std::filesystem::path path = path_of("hylix_model_file_malformed", GetParam(), extension);
                ASSERT_NO_FATAL_FAILURE(write_text(path, text));

                const std::expected<Model, ReadError> read = Model::read(path);
                remove_file(path);

                ASSERT_FALSE(read.has_value());
                EXPECT_EQ(read.error().failure, ReadFailure::kMalformed);
                EXPECT_THAT(read.error().text, HasSubstr(path.string()));
            }
        }

        TEST_P(ModelFileTest, AReadOfAModelTheLibraryDoesNotHoldIsRefusedSo)
        {
            const std::filesystem::path quadratic = path_of("hylix_model_file_quadratic", GetParam(), "lp");
            ASSERT_NO_FATAL_FAILURE(write_text(quadratic, "min\n obj: x + [ x^2 ]/2\nst\n c: x >= 1\nend\n"));
            const std::filesystem::path semi = path_of("hylix_model_file_semi", GetParam(), "lp");
            ASSERT_NO_FATAL_FAILURE(
                write_text(semi, "min\n obj: x\nst\n c: x >= 1\nbounds\n x <= 5\nsemi-continuous\n x\nend\n"));

            const std::expected<Model, ReadError> of_quadratic = Model::read(quadratic);
            const std::expected<Model, ReadError> of_semi = Model::read(semi);
            remove_file(quadratic);
            remove_file(semi);

            ASSERT_FALSE(of_quadratic.has_value());
            EXPECT_EQ(of_quadratic.error().failure, ReadFailure::kQuadraticObjective);
            EXPECT_THAT(of_quadratic.error().text, HasSubstr(quadratic.string()));
            ASSERT_FALSE(of_semi.has_value());
            EXPECT_EQ(of_semi.error().failure, ReadFailure::kSemiVariable);
            EXPECT_THAT(of_semi.error().text, HasSubstr("`x`"));
        }

        TEST_P(ModelFileTest, AReadOfAnInfiniteCostIsRefusedNamingTheVariable)
        {
            const std::filesystem::path path = path_of("hylix_model_file_infinite_cost", GetParam(), "lp");
            ASSERT_NO_FATAL_FAILURE(write_text(path, "min\n obj: x + 1e25 y\nst\n c: x + y >= 1\nend\n"));

            const std::expected<Model, ReadError> read = Model::read(path);
            remove_file(path);

            ASSERT_FALSE(read.has_value());
            EXPECT_EQ(read.error().failure, ReadFailure::kInfiniteCost);
            EXPECT_EQ(read.error().text,
                      absl::StrCat("`", path.string(),
                                   "` holds the cost inf of the variable `y`, at or beyond the "
                                   "infinite cost of a model, which the library does not hold"));
        }

        // The lines a log handler is handed, kept.
        struct KeptLines
        {
            std::vector<std::string> lines;
        };

        // A model set up to read into: its log on or off as `output` says, never to the console, its lines handed to
        // `kept`, and a time limit of seven seconds.
        Model reader_model(const bool output, KeptLines& kept)
        {
            Model model;
            model.set(LogSettings::kOutput, output);
            model.set(LogSettings::kToConsole, false);
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{7.0}));
            model.on_log([&kept](const LogLine& line)
            {
                kept.lines.emplace_back(line.text);
            });
            return model;
        }

        TEST_P(ModelFileTest, AReadIntoAModelKeepsItsSettingsAndItsHandlers)
        {
            const std::filesystem::path path = path_of("hylix_model_file_into", GetParam(), "lp");
            // The LP reader warns in its log of the constant on the left of the constraint, which it leaves out.
            ASSERT_NO_FATAL_FAILURE(write_text(path, "min\n obj: x\nst\n c: x + 1 >= 1\nend\n"));
            KeptLines quiet;
            KeptLines logged;

            const std::expected<Model, ReadError> from_quiet = Model::read(path, reader_model(false, quiet));
            const std::expected<Model, ReadError> from_logged = Model::read(path, reader_model(true, logged));
            remove_file(path);

            if (!from_quiet.has_value() || !from_logged.has_value())
            {
                FAIL() << "both reads should be taken";
            }
            EXPECT_THAT(quiet.lines, ::testing::IsEmpty());
            EXPECT_THAT(logged.lines, ::testing::Not(::testing::IsEmpty()));
            EXPECT_FALSE(from_quiet->get(LogSettings::kOutput));
            EXPECT_EQ(from_quiet->get(RunSettings::kTimeLimit), Limit<Seconds>::at(Seconds{7.0}));
            EXPECT_EQ(from_logged->variable_count(), std::size_t{1});
            EXPECT_TRUE(testing::has_highs_callback(*from_logged));
        }

        TEST_P(ModelFileTest, AReadOfAFileThatCannotBeOpenedIsRefusedSo)
        {
            const std::filesystem::path path = path_of("hylix_model_file_closed", GetParam(), "mps");
            ASSERT_NO_FATAL_FAILURE(write_text(path, "NAME closed\nROWS\n N obj\nCOLUMNS\nRHS\nENDATA\n"));
            std::error_code error;
            std::filesystem::permissions(path, std::filesystem::perms::none, error);
            ASSERT_FALSE(error);
            if (std::ifstream(path).is_open())
            {
                std::filesystem::permissions(path, std::filesystem::perms::owner_all, error);
                remove_file(path);
                GTEST_SKIP() << "the test runs where a file of no permission still opens";
            }

            const std::expected<Model, ReadError> read = Model::read(path);
            std::filesystem::permissions(path, std::filesystem::perms::owner_all, error);
            remove_file(path);

            ASSERT_FALSE(read.has_value());
            EXPECT_EQ(read.error().failure, ReadFailure::kCannotOpen);
        }

        TEST_P(ModelFileTest, AWriteToAFormatHighsDoesNotWriteIsRefusedAndWritesNothing)
        {
            Model model = new_model();
            build_every_kind(model, true, false);
            const std::filesystem::path path = path_of("hylix_model_file_other_write", GetParam(), "txt");
            remove_file(path);

            const std::expected<void, WriteError> written = model.write(path);

            ASSERT_FALSE(written.has_value());
            EXPECT_EQ(written.error().failure, WriteFailure::kFormatNotWritten);
            EXPECT_THAT(written.error().text, HasSubstr(path.string()));
            EXPECT_FALSE(file_exists(path));
        }

        TEST_P(ModelFileTest, AWriteIntoADirectoryThatDoesNotExistIsRefusedAsCannotWrite)
        {
            Model model = new_model();
            build_every_kind(model, true, false);
            const std::filesystem::path path =
                std::filesystem::path(::testing::TempDir()) / "hylix_model_file_no_such_directory" / "model.mps";

            const std::expected<void, WriteError> written = model.write(path);

            ASSERT_FALSE(written.has_value());
            EXPECT_EQ(written.error().failure, WriteFailure::kCannotWrite);
            EXPECT_THAT(written.error().text, HasSubstr(path.string()));
        }

        // The refusal `model.write(path)` gives: its case and its sentence, which must be one. Nothing may stand at
        // `path` after it.
        WriteError refusal_of(const Model& model, const std::filesystem::path& path)
        {
            remove_file(path);
            const std::expected<void, WriteError> written = model.write(path);
            EXPECT_FALSE(written.has_value()) << "the write of " << path << " should be refused";
            EXPECT_FALSE(file_exists(path)) << "a refused write should write nothing at " << path;
            remove_file(path);
            return written.has_value() ? WriteError{.failure = WriteFailure::kCannotWrite, .text = {}}
                                       : written.error();
        }

        // The sentence of the refusal of the name `name` of `element` in the file `path`, for `reason`.
        template<typename I>
            requires(Index<I>)
        std::string name_refusal(const std::string_view name, const I element, const std::filesystem::path& path,
                                 const std::string_view reason)
        {
            return absl::StrCat("the name `", name, "` of ", element, " cannot stand in `", path.string(),
                                "`: ", reason);
        }

        // A model of one variable and one constraint over it, both named, the variable of cost 1 within `[0, 5]`.
        Model named_pair(const testing::ModelHistory history, const std::string_view variable,
                         const std::string_view constraint)
        {
            Model model = model_after(history);
            const Variable x =
                model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 5.0), .objective = 1.0}, variable);
            model.add_constraint(x <= 4, constraint);
            return model;
        }

        TEST_P(ModelFileTest, ANameAFormatCannotHoldIsRefusedNamingTheElementAtFault)
        {
            Model model = new_model();
            build_every_kind(model, true, false);
            model.set_name(Variable(variable_id(1)), "y z");
            const std::filesystem::path mps = path_of("hylix_model_file_space", GetParam(), "mps");
            const std::filesystem::path lp = path_of("hylix_model_file_space", GetParam(), "lp");

            const WriteError to_mps = refusal_of(model, mps);
            const WriteError to_lp = refusal_of(model, lp);

            EXPECT_EQ(to_mps.failure, WriteFailure::kNameNotReadBack);
            EXPECT_EQ(to_mps.text, name_refusal("y z", variable_id(1), mps, "an MPS file holds no space in a name"));
            EXPECT_EQ(to_lp.failure, WriteFailure::kNameNotReadBack);
            EXPECT_EQ(to_lp.text,
                      name_refusal("y z", variable_id(1), lp, "it holds a character the LP format does not take"));
            EXPECT_EQ(model.name(Variable(variable_id(1))), "y z");
        }

        TEST_P(ModelFileTest, ANameTheLpReaderCannotReadBackIsRefused)
        {
            const std::filesystem::path lp = path_of("hylix_model_file_lp_name", GetParam(), "lp");
            const char* const number = "the LP reader reads a name that begins with a digit, or with `.` and a "
                                       "digit, as a number";
            for (const auto& [variable, constraint, offender, reason] : {
                     std::tuple{"end", "c", "end", "the LP reader takes it for a section keyword"},
                     std::tuple{"General", "c", "General", "the LP reader takes it for a section keyword"},
                     std::tuple{"inf", "c", "inf", "the LP reader reads it as the infinity"},
                     std::tuple{"1x", "c", "1x", number},
                     std::tuple{".5x", "c", ".5x", number},
                     std::tuple{"x", "2c", "2c", number},
                 })
            {
                SCOPED_TRACE(offender);
                const Model model = named_pair(GetParam(), variable, constraint);
                const bool is_variable = std::string_view(variable) == offender;

                const WriteError refused = refusal_of(model, lp);

                EXPECT_EQ(refused.failure, WriteFailure::kNameNotReadBack);
                EXPECT_EQ(refused.text,
                          is_variable ? name_refusal(offender, variable_id(0), lp, reason)
                                      : name_refusal(offender, constraint_id(0), lp, reason));
            }
            const Model longer = named_pair(GetParam(), std::string(256, 'x'), "c");
            EXPECT_EQ(refusal_of(longer, lp).failure, WriteFailure::kNameNotReadBack);
            for (const auto& [variable, constraint] : {std::pair{"free", "end"}, std::pair{"e1", "inf"}})
            {
                SCOPED_TRACE(variable);
                const Model model = named_pair(GetParam(), variable, constraint);

                EXPECT_TRUE(model.write(lp).has_value());
                remove_file(lp);
            }
            const Model longest = named_pair(GetParam(), std::string(255, 'x'), "c");
            EXPECT_TRUE(longest.write(lp).has_value());
            remove_file(lp);
        }

        TEST_P(ModelFileTest, ANameTheMpsReaderCannotReadBackIsRefused)
        {
            const std::filesystem::path mps = path_of("hylix_model_file_mps_name", GetParam(), "mps");
            for (const auto& [variable, constraint, offender, reason] : {
                     std::tuple{"objsense", "c", "objsense", "the MPS reader takes it for a section keyword"},
                     std::tuple{"QSECTION", "c", "QSECTION", "the MPS reader takes it for a section keyword"},
                     std::tuple{"x", "'MARKER'", "'MARKER'",
                                "the MPS reader takes it for a marker of integer variables"},
                 })
            {
                SCOPED_TRACE(offender);
                const Model model = named_pair(GetParam(), variable, constraint);
                const bool is_variable = std::string_view(variable) == offender;

                const WriteError refused = refusal_of(model, mps);

                EXPECT_EQ(refused.failure, WriteFailure::kNameNotReadBack);
                EXPECT_EQ(refused.text,
                          is_variable ? name_refusal(offender, variable_id(0), mps, reason)
                                      : name_refusal(offender, constraint_id(0), mps, reason));
            }
            const Model kept = named_pair(GetParam(), "RHS", "end");
            EXPECT_TRUE(kept.write(mps).has_value());
            remove_file(mps);
        }

        TEST_P(ModelFileTest, AConstraintNamedAsTheObjectiveOfAnMpsFileIsRefused)
        {
            const std::filesystem::path source = path_of("hylix_model_file_objective_source", GetParam(), "mps");
            ASSERT_NO_FATAL_FAILURE(
                write_text(source, "NAME named\nROWS\n N cost\n L c\nCOLUMNS\n x cost 1 c 1\nRHS\n rhs c 4\nENDATA\n"));
            std::optional<Model> read = read_back(source);
            remove_file(source);
            if (!read.has_value())
            {
                FAIL() << "`read` should be present";
            }
            read->set_name(ConstraintId{0}, "cost");
            const std::filesystem::path path = path_of("hylix_model_file_objective", GetParam(), "mps");

            const WriteError refused = refusal_of(*read, path);

            EXPECT_EQ(refused.failure, WriteFailure::kNameNotReadBack);
            EXPECT_EQ(refused.text,
                      name_refusal("cost", ConstraintId{0}, path, "the MPS file gives it to the objective"));
        }

        TEST_P(ModelFileTest, ANameHeldTwiceIsRefusedNamingItsSecondHolder)
        {
            Model model = new_model();
            build_every_kind(model, true, false);
            model.set_name(constraint_id(2), "equal");
            const std::filesystem::path path = path_of("hylix_model_file_twice", GetParam(), "mps");

            const WriteError refused = refusal_of(model, path);

            EXPECT_EQ(refused.failure, WriteFailure::kNameHeldTwice);
            EXPECT_EQ(refused.text,
                      name_refusal("equal", constraint_id(2), path, absl::StrCat(constraint_id(0), " holds it too")));
        }

        TEST_P(ModelFileTest, ANameHighsWouldGiveAnUnnamedElementIsRefused)
        {
            Model model = new_model();
            build_every_kind(model, false, false);
            model.set_name(Variable(variable_id(1)), "c_ekk0");
            const std::filesystem::path path = path_of("hylix_model_file_made_up", GetParam(), "mps");

            const WriteError refused = refusal_of(model, path);

            EXPECT_EQ(refused.failure, WriteFailure::kNameHeldTwice);
            EXPECT_EQ(refused.text,
                      name_refusal("c_ekk0", variable_id(1), path, "highs gives it to an element that has no name"));
        }

        // Builds on `model` an ordinary model, every variable and constraint named, of every kind of each:
        //
        //     maximise 2x + 3y - z + w + 3
        //     equal: x + y = 2
        //     upper: x - z <= 4
        //     lower: y + w >= -1
        //     ranged: 1 <= x + 2w <= 4
        //     off: x + y + z, with no bound
        //     x continuous in [0, 10]; y integer in [-2, 5]; z binary; w continuous and free; spare continuous,
        //     of no cost and no entry, within the default bounds; lone integer, of no cost and no entry, fixed at 3
        void build_ordinary(Model& model)
        {
            build_every_kind(model, true, true);
            const Variable x = Variable(model.find_variable("x").value_or(Variable(VariableId{})).id());
            const Variable y = Variable(model.find_variable("y").value_or(Variable(VariableId{})).id());
            const Variable z = Variable(model.find_variable("z").value_or(Variable(VariableId{})).id());
            model.add_constraint(between(-kInfinity, x + y + z, kInfinity), "off");
            model.add_variable(VariableSpec{}, "spare");
            model.add_variable(VariableSpec{.bounds = Bounds::equal(3.0), .type = VariableType::kInteger}, "lone");
        }

        // Whether `read` holds the variables and constraints of `written`, each by its name: the same bounds, kind and
        // cost of each variable, and the same bounds and entries, by the names of their variables, of each
        // constraint; and the same sense and constant of the objective.
        ::testing::AssertionResult same_by_name(const Model& read, const Model& written)
        {
            const testing::HighsModel got = testing::highs_model_of(read);
            const testing::HighsModel put = testing::highs_model_of(written);
            if (got.columns.size() != put.columns.size() || got.rows.size() != put.rows.size() ||
                got.sense != put.sense || got.offset != put.offset)
            {
                return ::testing::AssertionFailure() << "the counts or the objective differ";
            }
            const auto column_named = [&got](const std::optional<std::string>& name) -> const testing::HighsColumn*
            {
                for (const testing::HighsColumn& column : got.columns)
                {
                    if (column.name == name)
                    {
                        return &column;
                    }
                }
                return nullptr;
            };
            for (const testing::HighsColumn& column : put.columns)
            {
                const testing::HighsColumn* const found = column_named(column.name);
                if (found == nullptr || !(*found == column))
                {
                    return ::testing::AssertionFailure() << "the variable `" << column.name.value_or("") << "` differs";
                }
            }
            const auto entries_by_name = [](const testing::HighsModel& model, const testing::HighsRow& row)
            {
                std::vector<std::pair<std::string, double>> entries;
                entries.reserve(row.entries.size());
                for (const testing::HighsEntry& entry : row.entries)
                {
                    entries.emplace_back(model.columns.at(entry.column).name.value_or(""), entry.value);
                }
                std::ranges::sort(entries);
                return entries;
            };
            for (const testing::HighsRow& row : put.rows)
            {
                const auto found = std::ranges::find(got.rows, row.name, &testing::HighsRow::name);
                if (found == got.rows.end() || found->lower != row.lower || found->upper != row.upper ||
                    entries_by_name(got, *found) != entries_by_name(put, row))
                {
                    return ::testing::AssertionFailure() << "the constraint `" << row.name.value_or("") << "` differs";
                }
            }
            return ::testing::AssertionSuccess();
        }

        TEST_P(ModelFileTest, AnOrdinaryModelIsWrittenOnceWhatItsFormatCannotHoldIsMended)
        {
            const std::filesystem::path mps = path_of("hylix_model_file_ordinary", GetParam(), "mps");
            const std::filesystem::path lp = path_of("hylix_model_file_ordinary", GetParam(), "lp");
            Model model = new_model();
            build_ordinary(model);
            const ConstraintId off = model.find_constraint("off").value_or(ConstraintId{});
            const ConstraintId ranged = model.find_constraint("ranged").value_or(ConstraintId{});
            const Variable spare = model.find_variable("spare").value_or(Variable(VariableId{}));
            const Variable lone = model.find_variable("lone").value_or(Variable(VariableId{}));

            const WriteError free_in_mps = refusal_of(model, mps);
            const WriteError free_in_lp = refusal_of(model, lp);
            model.remove(off);
            const WriteError kind_in_mps = refusal_of(model, mps);
            model.set_bounds(lone, Bounds::between(2.0, 3.0));
            const std::expected<void, WriteError> to_mps = model.write(mps);
            const std::optional<Model> from_mps = to_mps.has_value() ? read_back(mps) : std::nullopt;
            remove_file(mps);
            const ::testing::AssertionResult mps_same = from_mps.has_value()
                ? same_by_name(*from_mps, model)
                : ::testing::AssertionFailure() << "the MPS file should be read back";
            const WriteError ranged_in_lp = refusal_of(model, lp);
            model.set_bounds(ranged, Bounds::at_most(4.0));
            const WriteError spare_in_lp = refusal_of(model, lp);
            model.set_objective_coefficient(spare, 0.5);
            const std::expected<void, WriteError> to_lp = model.write(lp);
            const std::optional<Model> from_lp = to_lp.has_value() ? read_back(lp) : std::nullopt;
            remove_file(lp);

            const std::string no_bound = absl::StrCat(off, " has no bound, and `");
            EXPECT_EQ(free_in_mps.failure, WriteFailure::kConstraintWithNoBound);
            EXPECT_THAT(free_in_mps.text, ::testing::StartsWith(no_bound));
            EXPECT_EQ(free_in_lp.failure, WriteFailure::kConstraintWithNoBound);
            EXPECT_EQ(kind_in_mps.failure, WriteFailure::kKindNotWritten);
            EXPECT_THAT(kind_in_mps.text, ::testing::StartsWith(absl::StrCat(lone.id(), " is integer")));
            EXPECT_EQ(ranged_in_lp.failure, WriteFailure::kConstraintWithTwoBounds);
            EXPECT_THAT(ranged_in_lp.text, ::testing::StartsWith(absl::StrCat(ranged, " has two different")));
            EXPECT_EQ(spare_in_lp.failure, WriteFailure::kVariableNotWritten);
            EXPECT_THAT(spare_in_lp.text, ::testing::StartsWith(absl::StrCat(spare.id(), " has no cost")));
            EXPECT_TRUE(to_mps.has_value());
            EXPECT_TRUE(mps_same);
            ASSERT_TRUE(to_lp.has_value());
            if (!from_lp.has_value())
            {
                FAIL() << "`from_lp` should be present";
            }
            EXPECT_TRUE(same_by_name(*from_lp, model));
        }

        TEST_P(ModelFileTest, AModelOfSomeNamesKeepsThemAndHighsNamesTheRest)
        {
            Model model = new_model();
            build_every_kind(model, false, false);
            model.set_name(Variable(variable_id(2)), "z");
            const std::filesystem::path path = path_of("hylix_model_file_some_names", GetParam(), "mps");

            ASSERT_TRUE(model.write(path).has_value());
            const std::optional<Model> read = read_back(path);
            remove_file(path);

            if (!read.has_value())
            {
                FAIL() << "`read` should be present";
            }
            EXPECT_EQ(read->name(Variable(VariableId{2})), "z");
            EXPECT_EQ(read->name(Variable(VariableId{0})), "c_ekk0");
            EXPECT_EQ(held_without_name(*read, false), held_without_name(model, false));
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of a model's files, run once per history.
        using ModelFileDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelFileDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelFileDeathTest, AReadIntoAModelThatHasGivenAnIdDies)
        {
            const std::filesystem::path path = path_of("hylix_model_file_into_used", GetParam(), "lp");
            ASSERT_NO_FATAL_FAILURE(write_text(path, "min\n obj: x\nst\n c: x >= 1\nend\n"));

            Model used = new_model();
            used.add_variable();
            EXPECT_DEATH(static_cast<void>(Model::read(path, std::move(used)).has_value()),
                         absl::StrCat("called `Model::read` with a model that has given ", variables_before() + 1,
                                      " variables and ", constraints_before(), " constraints"));
            remove_file(path);
        }

        TEST_P(ModelFileDeathTest, AWriteOfAModelMovedFromDies)
        {
            Model model = new_model();
            const Model taken = std::move(model);

            // NOLINTNEXTLINE(bugprone-use-after-move): a model moved from is what is tested.
            EXPECT_DEATH(
                static_cast<void>(model.write(path_of("hylix_model_file_moved", GetParam(), "mps")).has_value()),
                "called a member of a `Model` that was moved from");
        }

#endif

    } // namespace
} // namespace hylix
