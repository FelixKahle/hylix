// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A model as HiGHS holds it, read through HiGHS directly into plain data: `highs_model_of(model)`, and the plain
/// structs it gives, `HighsModel`, `HighsColumn`, `HighsRow` and `HighsEntry`; and whether HiGHS holds a callback of
/// the model, `has_highs_callback(model)`. Each reaches the model's backend past its members, so that a test may read
/// it from a handler.
///
/// A test reads a model it built two ways: through the model's own reads, and through this, which reads the `Highs`
/// instance and shares no code with them, so that a wrong read and a wrong write cannot agree by being the same
/// mistake. The header includes nothing of HiGHS, so a test that uses it needs no include directory of HiGHS; its
/// compiled half, `highs_model.cc`, is the one file of the test library that includes HiGHS, and is built into the
/// tests' own static library, `hylix_testing`.
///
/// The file uses `model.h`, `objective_sense.h` and `variable_spec.h` of the library. The tests of the model use it.

#ifndef HYLIX_TESTING_HIGHS_MODEL_H_C316EBA5_4942_4759_B52B_1CC5764DF858
#define HYLIX_TESTING_HIGHS_MODEL_H_C316EBA5_4942_4759_B52B_1CC5764DF858

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"

namespace hylix::testing
{
    /// A column of HiGHS: what HiGHS holds for one variable. Plain data.
    struct HighsColumn
    {
        /// The cost, the coefficient in the objective.
        double cost;
        /// The lower bound; `-inf` where there is none.
        double lower;
        /// The upper bound; `inf` where there is none.
        double upper;
        /// The kind.
        VariableType type;
        /// The name; absent where HiGHS holds none, or an empty one.
        std::optional<std::string> name;

        /// Whether two columns hold the same values.
        friend bool operator==(const HighsColumn&, const HighsColumn&) = default;
    };

    /// An entry of a row: a column and its coefficient. Plain data.
    struct HighsEntry
    {
        /// The position of the column.
        std::size_t column;
        /// The coefficient.
        double value;

        /// Whether two entries hold the same column and coefficient.
        friend bool operator==(const HighsEntry&, const HighsEntry&) = default;
    };

    /// A row of HiGHS: what HiGHS holds for one constraint. Plain data.
    struct HighsRow
    {
        /// The lower bound; `-inf` where there is none.
        double lower;
        /// The upper bound; `inf` where there is none.
        double upper;
        /// The entries, sorted by column.
        std::vector<HighsEntry> entries;
        /// The name; absent where HiGHS holds none, or an empty one.
        std::optional<std::string> name;

        /// Whether two rows hold the same values.
        friend bool operator==(const HighsRow&, const HighsRow&) = default;
    };

    /// A model as HiGHS holds it. Plain data.
    struct HighsModel
    {
        /// The name of the model; absent where HiGHS holds an empty one.
        std::optional<std::string> name;
        /// Whether the objective is minimised or maximised.
        ObjectiveSense sense;
        /// The constant of the objective.
        double offset;
        /// The columns, in the order HiGHS holds them.
        std::vector<HighsColumn> columns;
        /// The rows, in the order HiGHS holds them.
        std::vector<HighsRow> rows;

        /// Whether two models hold the same values.
        friend bool operator==(const HighsModel&, const HighsModel&) = default;
    };

    /// The model `model` as HiGHS holds it, read through HiGHS's own reads of the `Highs` instance.
    ///
    /// @param model The model.
    /// @return Its columns, rows, objective and names as HiGHS holds them.
    /// @pre `model` was not moved from.
    [[nodiscard]] HighsModel highs_model_of(const Model& model);

    /// Whether the `Highs` instance of `model` holds a callback: a function HiGHS calls back, for its log or to ask
    /// whether to go on. Read from the callback HiGHS keeps beside its log.
    ///
    /// @param model The model.
    /// @return `true` where a callback is set.
    /// @pre `model` was not moved from.
    [[nodiscard]] bool has_highs_callback(const Model& model);
} // namespace hylix::testing

#endif // HYLIX_TESTING_HIGHS_MODEL_H_C316EBA5_4942_4759_B52B_1CC5764DF858
