// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/testing/highs_model.h"

namespace hylix::testing
{
    /// What reaches the `Highs` instance of a model: the friend `Model` names for the test library.
    class HighsModelReader
    {
    public:
        /// The solver of `model`.
        ///
        /// @param model The model.
        /// @return Its `Highs` instance.
        /// @pre `model` was not moved from.
        [[nodiscard]] static const Highs& highs_of(const Model& model)
        {
            return backend_of(model).highs();
        }

        /// The solver of `model`, to change an option the library does not lend yet.
        ///
        /// @param model The model.
        /// @return Its `Highs` instance.
        /// @pre `model` was not moved from.
        [[nodiscard]] static Highs& highs_of(Model& model)
        {
            return backend_of(model).highs();
        }

    private:
        /// The backend of `model`, reached past its members, so that a test may read it from a handler, where a
        /// member of the model may not be called.
        ///
        /// @param model The model.
        /// @return Its backend.
        /// @pre `model` was not moved from.
        [[nodiscard]] static Backend& backend_of(const Model& model)
        {
            // A check, not a `DCHECK`: the test library reads a model in every build.
            CHECK(model.backend_ != nullptr) << "the test library should read no model that was moved from";
            return *model.backend_;
        }
    };

    // The checks of this file are `CHECK`s and not `DCHECK`s: the test library reads a model in every build, the
    // release ones among them, and a read HiGHS refuses must end the test there rather than hand it wrong data.
    namespace
    {
        // A count or a position HiGHS reports, as a `std::size_t`.
        std::size_t as_size(const HighsInt value)
        {
            CHECK(value >= 0) << "highs should report no negative count or position; it reported " << value;
            // Exact: not negative, by the check above.
            return static_cast<std::size_t>(value);
        }

        // The kind of the library a kind of HiGHS is, written apart from the library's own conversion.
        VariableType type_of(const HighsVarType kind)
        {
            CHECK(kind == HighsVarType::kContinuous || kind == HighsVarType::kInteger)
                << "a model built by the library should hold only continuous and integer columns";
            return kind == HighsVarType::kInteger ? VariableType::kInteger : VariableType::kContinuous;
        }

        // The name of the column or the row `index`, through `getColName` or `getRowName` as `read` asks; absent
        // where HiGHS holds an empty one. HiGHS is asked only where it holds names, `held` of them: asked for a name
        // it does not hold, it would write an error to its log.
        template<typename Read>
            requires(std::invocable<Read&, HighsInt, std::string&>)
        std::optional<std::string> name_at(const HighsInt index, const std::size_t held, Read read)
        {
            if (as_size(index) >= held)
            {
                return std::nullopt;
            }
            std::string name;
            CHECK(read(index, name) == HighsStatus::kOk) << "highs should give a name it holds, at " << index;
            if (name.empty())
            {
                return std::nullopt;
            }
            return name;
        }

        // The columns, read one by one through `getCols` and `getColName`.
        std::vector<HighsColumn> columns_of(const Highs& highs)
        {
            std::vector<HighsColumn> columns;
            for (HighsInt column = 0; column < highs.getNumCol(); ++column)
            {
                HighsInt count = 0;
                double cost = 0.0;
                double lower = 0.0;
                double upper = 0.0;
                HighsInt entries = 0;
                CHECK(highs.getCols(column, column, count, &cost, &lower, &upper, entries, nullptr, nullptr, nullptr) ==
                      HighsStatus::kOk)
                    << "highs should give the column " << column;
                HighsVarType kind = HighsVarType::kContinuous;
                CHECK(highs.getColIntegrality(column, kind) == HighsStatus::kOk)
                    << "highs should give the kind of the column " << column;
                columns.push_back(HighsColumn{
                    .cost = cost,
                    .lower = lower,
                    .upper = upper,
                    .type = type_of(kind),
                    .name = name_at(column, highs.getLp().col_names_.size(),
                                    [&highs](const HighsInt index, std::string& name)
                {
                    return highs.getColName(index, name);
                }),
                });
            }
            return columns;
        }

        // The rows, read one by one through `getRows` and `getRowName`, each row's entries sorted by column.
        std::vector<HighsRow> rows_of(const Highs& highs)
        {
            std::vector<HighsRow> rows;
            std::vector<HighsInt> indices(as_size(highs.getNumCol()));
            std::vector<double> values(as_size(highs.getNumCol()));
            for (HighsInt row = 0; row < highs.getNumRow(); ++row)
            {
                HighsInt count = 0;
                double lower = 0.0;
                double upper = 0.0;
                HighsInt entry_count = 0;
                HighsInt start = 0;
                CHECK(highs.getRows(row, row, count, &lower, &upper, entry_count, &start, indices.data(),
                                    values.data()) == HighsStatus::kOk)
                    << "highs should give the row " << row;
                std::vector<HighsEntry> entries;
                entries.reserve(as_size(entry_count));
                for (std::size_t entry = 0; entry < as_size(entry_count); ++entry)
                {
                    entries.push_back(HighsEntry{
                        .column = as_size(indices[entry]),
                        .value = values[entry],
                    });
                }
                std::ranges::sort(entries, {}, &HighsEntry::column);
                rows.push_back(HighsRow{
                    .lower = lower,
                    .upper = upper,
                    .entries = std::move(entries),
                    .name = name_at(row, highs.getLp().row_names_.size(),
                                    [&highs](const HighsInt index, std::string& name)
                {
                    return highs.getRowName(index, name);
                }),
                });
            }
            return rows;
        }
    } // namespace

    HighsModel highs_model_of(const Model& model)
    {
        const Highs& highs = HighsModelReader::highs_of(model);
        ObjSense sense = ObjSense::kMinimize;
        CHECK(highs.getObjectiveSense(sense) == HighsStatus::kOk) << "highs should give the objective's sense";
        double offset = 0.0;
        CHECK(highs.getObjectiveOffset(offset) == HighsStatus::kOk) << "highs should give the objective's offset";
        const std::string& name = highs.getLp().model_name_;

        return HighsModel{
            .name = name.empty() ? std::nullopt : std::optional<std::string>(name),
            .sense = sense == ObjSense::kMaximize ? ObjectiveSense::kMaximize : ObjectiveSense::kMinimize,
            .offset = offset,
            .columns = columns_of(highs),
            .rows = rows_of(highs),
        };
    }

    bool has_highs_callback(const Model& model)
    {
        // HiGHS keeps a copy of the callback it is given beside its log, in options any caller may read.
        return static_cast<bool>(HighsModelReader::highs_of(model).getOptions().log_options.user_callback);
    }
} // namespace hylix::testing
