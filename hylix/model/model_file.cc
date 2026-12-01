// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A model's files: `Model::read`, which reads a file into a model through HiGHS's reader of its format, and
// `Model::write`, which writes a copy of the model through HiGHS's writer once it has found nothing in the model the
// file would not give back. Each refuses what it cannot do with the case, the element and the path.

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "highs/Highs.h"
#include "highs/io/FilereaderLp.h"
#include "highs/io/HighsIO.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsModelUtils.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/model/HighsModel.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/model/file_error.h"
#include "hylix/model/model.h"

namespace hylix
{
    namespace
    {
        // The section keywords of one token the LP reader knows, `kKeywords` of `io/LpReader.cpp`: a word that starts
        // a line, with no `:` after it, is read as one in any case.
        constexpr std::array<std::string_view, 25> kLpKeywords = {
            "minimize", "minimise", "minimum", "min",   "maximize", "maximise", "maximum", "max",     "st",
            "s.t.",     "st.",      "bounds",  "bound", "general",  "generals", "gen",     "integer", "integers",
            "binary",   "binaries", "bin",     "semi",  "semis",    "sos",      "end",
        };

        // The section keywords the MPS reader takes whatever follows them on a line, `HMpsFF::checkFirstWord`.
        constexpr std::array<std::string_view, 5> kMpsKeywordsWithText = {
            "NAME", "OBJSENSE", "QSECTION", "QCMATRIX", "CSECTION",
        };

        // Whether `text` and `word` are one word, letter case aside.
        bool equals_ignoring_case(const std::string_view text, const std::string_view word)
        {
            return std::ranges::equal(text, word, [](const char left, const char right)
            {
                return std::tolower(static_cast<unsigned char>(left)) ==
                    std::tolower(static_cast<unsigned char>(right));
            });
        }

        // Whether `text` is one of `words`, letter case aside.
        template<std::size_t kCount>
            requires(kCount > 0)
        bool is_one_of(const std::string_view text, const std::array<std::string_view, kCount>& words)
        {
            return std::ranges::any_of(words, [text](const std::string_view word)
            {
                return equals_ignoring_case(text, word);
            });
        }

        // Whether `name` begins as a number does to the LP reader: a digit, or a `.` and a digit (`Lexer::lex`).
        bool begins_as_a_number(const std::string_view name)
        {
            const auto is_digit = [](const char character)
            {
                return character >= '0' && character <= '9';
            };
            return is_digit(name.front()) || (name.size() > 1 && name[0] == '.' && is_digit(name[1]));
        }

        // Why the LP reader would not give back the name `name`, of a variable where `is_variable`; absent where it
        // would. A variable's name starts lines of the file, a constraint's is followed by `:`.
        std::optional<std::string_view> lp_name_fault(const std::string_view name, const bool is_variable)
        {
            if (name.find_first_not_of(kLegalLpFileColRowNameChar) != std::string_view::npos)
            {
                return "it holds a character the LP format does not take";
            }
            if (name.size() > LP_MAX_NAME_LENGTH)
            {
                return "it is longer than the 255 characters the LP format holds";
            }
            if (begins_as_a_number(name))
            {
                return "the LP reader reads a name that begins with a digit, or with `.` and a digit, as a number";
            }
            if (is_variable && (equals_ignoring_case(name, "inf") || equals_ignoring_case(name, "infinity")))
            {
                return "the LP reader reads it as the infinity";
            }
            if (is_variable && is_one_of(name, kLpKeywords))
            {
                return "the LP reader takes it for a section keyword";
            }
            return std::nullopt;
        }

        // Why the MPS reader would not give back the name `name`, of a variable where `is_variable`; absent where it
        // would. `objective` is the name the file gives the objective where the model holds one, empty otherwise.
        std::optional<std::string_view> mps_name_fault(const std::string_view name, const bool is_variable,
                                                       const std::string_view objective)
        {
            if (name.find(' ') != std::string_view::npos)
            {
                return "an MPS file holds no space in a name";
            }
            if (is_variable && is_one_of(name, kMpsKeywordsWithText))
            {
                return "the MPS reader takes it for a section keyword";
            }
            if (!is_variable && name == "'MARKER'")
            {
                return "the MPS reader takes it for a marker of integer variables";
            }
            if (!is_variable && !objective.empty() && name == objective)
            {
                return "the MPS file gives it to the objective";
            }
            return std::nullopt;
        }

        // A name at fault: where it stands among its kind, and why.
        struct NameFault
        {
            // The position of the element.
            std::size_t position;
            // Why the name is at fault.
            std::string reason;
            // The case of the refusal.
            WriteFailure failure;
        };

        // What a write checks the names of one kind against: the format, the kind, and the objective's name.
        struct NameRules
        {
            // The format of the file.
            HighsFileType type;
            // Whether the names are of variables.
            bool is_variable;
            // The name the MPS file gives the objective where the model holds one; empty otherwise.
            std::string_view objective;
        };

        // The first name of `names` the file would not give back, in their order.
        std::optional<NameFault> first_unreadable_name(const std::vector<std::string>& names, const NameRules& rules)
        {
            for (std::size_t position = 0; position < names.size(); ++position)
            {
                const std::string_view name = names[position];
                if (name.empty())
                {
                    continue;
                }
                const std::optional<std::string_view> reason = rules.type == HighsFileType::kLp
                    ? lp_name_fault(name, rules.is_variable)
                    : mps_name_fault(name, rules.is_variable, rules.objective);
                if (reason.has_value())
                {
                    return NameFault{
                        .position = position,
                        .reason = std::string(*reason),
                        .failure = WriteFailure::kNameNotReadBack,
                    };
                }
            }
            return std::nullopt;
        }

        // The first name of `names` held before by another, at its second holder; `first_holder` is told where the
        // first stands.
        std::optional<NameFault> first_name_held_twice(const std::vector<std::string>& names, std::size_t& first_holder)
        {
            std::unordered_map<std::string_view, std::size_t> holders;
            holders.reserve(names.size());
            for (std::size_t position = 0; position < names.size(); ++position)
            {
                if (names[position].empty())
                {
                    continue;
                }
                const auto [held, is_new] = holders.try_emplace(names[position], position);
                if (!is_new)
                {
                    first_holder = held->second;
                    return NameFault{
                        .position = position,
                        .reason = {},
                        .failure = WriteFailure::kNameHeldTwice,
                    };
                }
            }
            return std::nullopt;
        }

        // The first name of `names` that HiGHS's writer would give an element of `count` that has none: it names the
        // unnamed elements in order, `prefix` and a count from `suffix`, where some element has a name
        // (`normaliseNames`).
        std::optional<std::size_t> first_name_made_up_too(const std::vector<std::string>& names,
                                                          const std::size_t count, const std::string& prefix,
                                                          const HighsInt suffix)
        {
            const auto blanks = static_cast<std::size_t>(std::ranges::count_if(names, &std::string::empty)) +
                (count - std::min(count, names.size()));
            if (blanks == 0)
            {
                return std::nullopt;
            }
            for (std::size_t position = 0; position < names.size(); ++position)
            {
                const std::string_view name = names[position];
                if (!name.starts_with(prefix) || name.size() == prefix.size())
                {
                    continue;
                }
                const std::string_view digits = name.substr(prefix.size());
                if (digits.find_first_not_of("0123456789") != std::string_view::npos || digits.size() > 9 ||
                    (digits.size() > 1 && digits.front() == '0'))
                {
                    continue;
                }
                std::size_t number = 0;
                if (std::from_chars(digits.data(), digits.data() + digits.size(), number).ec != std::errc())
                {
                    continue;
                }
                // Exact: the suffix of a model's names is not negative.
                const auto first = static_cast<std::size_t>(suffix);
                if (number >= first && number < first + blanks)
                {
                    return position;
                }
            }
            return std::nullopt;
        }

        // The refusal of a write for `failure`, with `text`.
        std::unexpected<WriteError> refused_write(const WriteFailure failure, std::string text)
        {
            return std::unexpected(WriteError{
                .failure = failure,
                .text = std::move(text),
            });
        }

        // The refusal of a read for `failure`, with `text`.
        std::unexpected<ReadError> refused_read(const ReadFailure failure, std::string text)
        {
            return std::unexpected(ReadError{
                .failure = failure,
                .text = std::move(text),
            });
        }

        // Whether `type`, the format HiGHS reads off the name of a file, is one it reads and writes: its readers and
        // writers take a file whose extension is `mps` or `lp`, and no other (`Filereader::getFilereader`).
        bool is_read_and_written(const HighsFileType type)
        {
            return type == HighsFileType::kMps || type == HighsFileType::kLp;
        }

        // The refusal of a read of the file at `path` before HiGHS reads it: no file, no format, or no opening.
        std::optional<ReadError> refusal_before_reading(const std::filesystem::path& path)
        {
            const std::string file = path.string();
            std::error_code error;
            if (!std::filesystem::is_regular_file(path, error))
            {
                return ReadError{
                    .failure = ReadFailure::kNoSuchFile,
                    .text = absl::StrCat("there is no file at `", file, "`"),
                };
            }
            if (!is_read_and_written(getFileType(file)))
            {
                return ReadError{
                    .failure = ReadFailure::kFormatNotRead,
                    .text = absl::StrCat("`", file,
                                         "` names no format highs reads: its extension is neither `mps` nor `lp`, and "
                                         "this build reads no compressed file"),
                };
            }
            if (!std::ifstream(path).is_open())
            {
                return ReadError{
                    .failure = ReadFailure::kCannotOpen,
                    .text = absl::StrCat("the file `", file, "` cannot be opened for reading"),
                };
            }
            return std::nullopt;
        }

        // The name HiGHS holds for the column at `column` of `lp`, empty where it holds none.
        std::string_view column_name(const HighsLp& lp, const std::size_t column)
        {
            return column < lp.col_names_.size() ? std::string_view(lp.col_names_[column]) : std::string_view();
        }

        // The refusal of what HiGHS read from `file` into `held` that the library does not hold.
        std::optional<ReadError> refusal_of_what_was_read(const std::string& file, const HighsModel& held)
        {
            if (held.hessian_.dim_ > 0)
            {
                return ReadError{
                    .failure = ReadFailure::kQuadraticObjective,
                    .text = absl::StrCat("`", file, "` holds a quadratic objective, which the library does not hold"),
                };
            }
            const HighsLp& lp = held.lp_;
            for (std::size_t column = 0; column < lp.integrality_.size(); ++column)
            {
                if (lp.integrality_[column] == HighsVarType::kSemiContinuous ||
                    lp.integrality_[column] == HighsVarType::kSemiInteger)
                {
                    return ReadError{
                        .failure = ReadFailure::kSemiVariable,
                        .text = absl::StrCat("`", file, "` holds the semi-continuous or semi-integer variable `",
                                             column_name(lp, column), "`, which the library does not hold"),
                    };
                }
            }
            for (std::size_t column = 0; column < lp.col_cost_.size(); ++column)
            {
                if (std::isinf(lp.col_cost_[column]))
                {
                    return ReadError{
                        .failure = ReadFailure::kInfiniteCost,
                        .text = absl::StrCat("`", file, "` holds the cost ", lp.col_cost_[column], " of the variable `",
                                             column_name(lp, column),
                                             "`, at or beyond the infinite cost of a model, which the library does "
                                             "not hold"),
                    };
                }
            }
            return std::nullopt;
        }

        // The refusal of the name `name` of `element` in the file `file` for `fault`.
        template<typename I>
            requires(Index<I>)
        WriteError name_refusal(const std::string_view name, const I element, const NameFault& fault,
                                const std::string& file)
        {
            return WriteError{
                .failure = fault.failure,
                .text =
                    absl::StrCat("the name `", name, "` of ", element, " cannot stand in `", file, "`: ", fault.reason),
            };
        }

        std::optional<WriteError> refusal_of_names(const Backend& model, const HighsModel& copy,
                                                   const HighsFileType type, const std::string& file)
        {
            const HighsLp& lp = copy.lp_;
            // The MPS writer gives the objective the name the model holds for it, unchecked against the rows, and makes
            // up one that no row holds where the model holds none (`findModelObjectiveName`).
            const std::string_view objective = lp.objective_name_;
            for (const bool is_variable : {true, false})
            {
                const std::vector<std::string>& names = is_variable ? lp.col_names_ : lp.row_names_;
                const NameRules rules{
                    .type = type,
                    .is_variable = is_variable,
                    .objective = objective,
                };
                std::optional<NameFault> fault = first_unreadable_name(names, rules);
                std::size_t first_holder = 0;
                if (!fault.has_value())
                {
                    fault = first_name_held_twice(names, first_holder);
                }
                if (fault.has_value() && fault->failure == WriteFailure::kNameHeldTwice)
                {
                    fault->reason = is_variable
                        ? absl::StrCat(model.columns().id_at(Column{first_holder}), " holds it too")
                        : absl::StrCat(model.rows().id_at(Row{first_holder}), " holds it too");
                }
                if (!fault.has_value())
                {
                    const std::size_t count = static_cast<std::size_t>(is_variable ? lp.num_col_ : lp.num_row_);
                    const std::optional<std::size_t> made_up = first_name_made_up_too(
                        names, count, is_variable ? kHighsUniqueColNamePrefix : kHighsUniquerowNamePrefix,
                        is_variable ? lp.col_name_suffix_ : lp.row_name_suffix_);
                    if (made_up.has_value())
                    {
                        fault = NameFault{
                            .position = *made_up,
                            .reason = "highs gives it to an element that has no name",
                            .failure = WriteFailure::kNameHeldTwice,
                        };
                    }
                }
                if (fault.has_value())
                {
                    return is_variable
                        ? name_refusal(names[fault->position], model.columns().id_at(Column{fault->position}), *fault,
                                       file)
                        : name_refusal(names[fault->position], model.rows().id_at(Row{fault->position}), *fault, file);
                }
            }
            return std::nullopt;
        }

        std::optional<WriteError> refusal_of_columns(const Backend& model, HighsModel& copy, const HighsFileType type,
                                                     const std::string& file)
        {
            HighsLp& lp = copy.lp_;
            lp.ensureColwise();
            const std::vector<HighsInt>& starts = lp.a_matrix_.start_;
            for (std::size_t column = 0; column < lp.col_cost_.size(); ++column)
            {
                DCHECK(column + 1 < starts.size()) << "highs should hold a start for the column " << column
                                                   << " and the next among its " << starts.size();
                const bool is_integer =
                    column < lp.integrality_.size() && lp.integrality_[column] == HighsVarType::kInteger;
                const bool is_silent = lp.col_cost_[column] == 0.0 && starts[column] == starts[column + 1];
                const double lower = lp.col_lower_[column];
                const double upper = lp.col_upper_[column];
                if (type == HighsFileType::kLp && is_silent && !is_integer && lower == 0.0 && upper == kHighsInf)
                {
                    return WriteError{
                        .failure = WriteFailure::kVariableNotWritten,
                        .text = absl::StrCat(model.columns().id_at(Column{column}),
                                             " has no cost, no entry and the default bounds, and `", file,
                                             "` would leave it out"),
                    };
                }
                if (type == HighsFileType::kMps && is_silent && is_integer &&
                    (lower == upper || (lower == -kHighsInf && upper == kHighsInf)))
                {
                    return WriteError{
                        .failure = WriteFailure::kKindNotWritten,
                        .text =
                            absl::StrCat(model.columns().id_at(Column{column}),
                                         " is integer with no cost, no entry and bounds equal or both infinite, and `",
                                         file, "` would not hold its kind"),
                    };
                }
            }
            return std::nullopt;
        }

        // The refusal of the first constraint or variable of `copy` that the format of `type` would not write as it
        // is: a constraint with no bound in either format first, then one with two bounds in LP, then the variables;
        // nothing where every element is written as it is.
        std::optional<WriteError> refusal_of_elements(const Backend& model, HighsModel& copy, const HighsFileType type,
                                                      const std::string& file)
        {
            const HighsLp& lp = copy.lp_;
            DCHECK(lp.row_lower_.size() == lp.row_upper_.size())
                << "highs should hold as many upper bounds of rows as lower ones: " << lp.row_upper_.size() << " and "
                << lp.row_lower_.size();
            for (std::size_t row = 0; row < lp.row_lower_.size(); ++row)
            {
                if (lp.row_lower_[row] == -kHighsInf && lp.row_upper_[row] == kHighsInf)
                {
                    return WriteError{
                        .failure = WriteFailure::kConstraintWithNoBound,
                        .text = absl::StrCat(model.rows().id_at(Row{row}), " has no bound, and `", file,
                                             "` would not hold it: remove it, or give it a bound"),
                    };
                }
            }
            for (std::size_t row = 0; type == HighsFileType::kLp && row < lp.row_lower_.size(); ++row)
            {
                const double lower = lp.row_lower_[row];
                const double upper = lp.row_upper_[row];
                if (lower > -kHighsInf && upper < kHighsInf && lower != upper)
                {
                    return WriteError{
                        .failure = WriteFailure::kConstraintWithTwoBounds,
                        .text = absl::StrCat(model.rows().id_at(Row{row}), " has two different finite bounds, which `",
                                             file, "` would write as two constraints under new names"),
                    };
                }
            }
            return refusal_of_columns(model, copy, type, file);
        }
    } // namespace

    std::expected<Model, ReadError> Model::read(const std::filesystem::path& path)
    {
        return read(path, Model());
    }

    std::expected<Model, ReadError> Model::read(const std::filesystem::path& path, Model&& into)
    {
        Backend& model = into.backend();
        DCHECK(model.columns().given_count() == 0 && model.rows().given_count() == 0)
            << "called `Model::read` with a model that has given " << model.columns().given_count() << " variables and "
            << model.rows().given_count() << " constraints";

        if (std::optional<ReadError> refusal = refusal_before_reading(path))
        {
            return std::unexpected(*std::move(refusal));
        }

        const std::string file = path.string();
        if (model.read_model(file) == HighsStatus::kError)
        {
            return refused_read(ReadFailure::kMalformed,
                                absl::StrCat("highs did not take `", file,
                                             "`: its reader found it malformed, or holding what highs's readers do "
                                             "not read (SOS sets, indicator rows, quadratic rows, cones, and in MPS "
                                             "the sections of delayed rows, cuts, general constraints and "
                                             "piecewise-linear functions), or it holds a bound or a coefficient "
                                             "beyond the limits of a model; the log of highs says which"));
        }
        if (std::optional<ReadError> refusal = refusal_of_what_was_read(file, model.highs().getModel()))
        {
            return std::unexpected(*std::move(refusal));
        }
        return std::move(into);
    }

    std::expected<void, WriteError> Model::write(const std::filesystem::path& path) const
    {
        const Backend& model = backend();
        const std::string file = path.string();
        const HighsFileType type = getFileType(file);
        if (!is_read_and_written(type))
        {
            return refused_write(
                WriteFailure::kFormatNotWritten,
                absl::StrCat("`", file, "` names no format highs writes: its extension is neither `mps` nor `lp`"));
        }

        HighsModel copy = model.highs().getModel();
        if (std::optional<WriteError> refusal = refusal_of_names(model, copy, type, file))
        {
            return std::unexpected(*std::move(refusal));
        }
        if (std::optional<WriteError> refusal = refusal_of_elements(model, copy, type, file))
        {
            return std::unexpected(*std::move(refusal));
        }

        // The writer normalises the names of the model it writes from; past the checks it names the unnamed elements
        // alone, and changes no name the model holds.
        static_cast<void>(normaliseNames(model.highs().getOptions().log_options, copy.lp_, type));
        if (model.write_copy(copy, file) == HighsStatus::kError)
        {
            return refused_write(
                WriteFailure::kCannotWrite,
                absl::StrCat("highs could not write `", file, "`: it could not open the file for writing"));
        }
        return {};
    }

} // namespace hylix
