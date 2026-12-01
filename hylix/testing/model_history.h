// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a model went through before a test builds on it: `ModelHistory`, a model that lived through one,
/// `model_after`, the ids a test's own elements then get, and the fixture that runs a test once per history,
/// `HistoryTest`.
///
/// A model that has removed nothing gives each element the id of its position, so a test of a fresh model cannot
/// tell a translation from an id to a position from the identity. A model that first added two variables and a
/// constraint and removed them gives its next variable the id 2 at column 0 and its next constraint the id 1 at row
/// 0: ids and positions differ, and by a different amount per kind, so a table taken for the other is caught too.
/// HiGHS holds the same model after either history, so every position a test reads back is the same in both; every
/// id the test expects is asked of the fixture, `variable_id(place)` and `constraint_id(place)`.
///
/// The file uses `model.h`, `variable_spec.h`, `bounds.h`, `comparison.h`, `arithmetic.h`, `variable.h` and
/// `typed_index.h` of the library, Abseil's printing and GoogleTest. The tests of the model use it.

#ifndef HYLIX_TESTING_MODEL_HISTORY_H_14FC2A0C_CF28_4F14_A4B3_CD74547EDE72
#define HYLIX_TESTING_MODEL_HISTORY_H_14FC2A0C_CF28_4F14_A4B3_CD74547EDE72

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/variable_spec.h"

namespace hylix::testing
{
    /// What a model went through before a test builds on it.
    enum class ModelHistory
    {
        /// Nothing: the model is new, and each id is its element's position.
        kFresh,
        /// Two variables, the first named and the second integer, and a named constraint over both, added; then the
        /// constraint removed and the two variables removed in one call. Each id of an element added after lies past
        /// its position, by 2 for a variable and by 1 for a constraint.
        kAfterRemovals,
    };

    /// Every history, in the order the tests run through them.
    inline constexpr std::array<ModelHistory, 2> kHistories = {ModelHistory::kFresh, ModelHistory::kAfterRemovals};

    /// The number of variables a model has given, and removed, before a test adds its own.
    ///
    /// @param history The history.
    /// @return 0 for a fresh model, 2 after the removals.
    [[nodiscard]] inline std::size_t variables_given_before(const ModelHistory history)
    {
        return history == ModelHistory::kFresh ? 0 : 2;
    }

    /// The number of constraints a model has given, and removed, before a test adds its own.
    ///
    /// @param history The history.
    /// @return 0 for a fresh model, 1 after the removals.
    [[nodiscard]] inline std::size_t constraints_given_before(const ModelHistory history)
    {
        return history == ModelHistory::kFresh ? 0 : 1;
    }

    /// Makes `model` live through `history`: nothing for a fresh model; two variables and a named constraint over
    /// both, added and then removed, the constraint first and the variables in one call, after the removals.
    ///
    /// @param model The model, which has given nothing yet.
    /// @param history The history.
    inline void live_through(Model& model, const ModelHistory history)
    {
        if (history == ModelHistory::kFresh)
        {
            return;
        }
        const std::array<Variable, 2> removed = {
            model.add_variable(VariableSpec{}, "removed_first"),
            model.add_variable(VariableSpec{.type = VariableType::kInteger}),
        };
        const ConstraintId row = model.add_constraint(removed[0] + 2 * removed[1] <= 1, "removed_row");
        model.remove(row);
        model.remove(removed);
    }

    /// A model of the name `name` that lived through `history`.
    ///
    /// @param history The history.
    /// @param name The name of the model; empty for none.
    /// @return The model, holding no element.
    [[nodiscard]] inline Model model_after(const ModelHistory history, const std::string_view name = {})
    {
        Model model(name);
        live_through(model, history);
        return model;
    }

    /// The name of a text file a test of `history` writes: `stem`, the history and `.txt`, so that the two runs of
    /// one test, which may run at once, write two files.
    ///
    /// @param stem The name of the file the test means.
    /// @param history The history of the run.
    /// @return `stem_fresh.txt` or `stem_after_removals.txt`.
    [[nodiscard]] inline std::string file_name_of(const std::string_view stem, const ModelHistory history)
    {
        return absl::StrCat(stem, history == ModelHistory::kFresh ? "_fresh" : "_after_removals", ".txt");
    }

    /// The name of a history in the name of a test.
    ///
    /// @param info The parameter of the test.
    /// @return `Fresh` or `AfterRemovals`.
    [[nodiscard]] inline std::string history_name(const ::testing::TestParamInfo<ModelHistory>& info)
    {
        return info.param == ModelHistory::kFresh ? "Fresh" : "AfterRemovals";
    }

    /// The fixture of a test run once per history: it makes the model a test builds on, and gives the ids the
    /// test's own elements get. GoogleTest asks a fixture to derive from its class.
    class HistoryTest : public ::testing::TestWithParam<ModelHistory>
    {
    protected:
        /// A model of the name `name` that lived through the test's history.
        ///
        /// @param name The name of the model; empty for none.
        /// @return The model, holding no element.
        [[nodiscard]] static Model new_model(const std::string_view name = {})
        {
            return model_after(GetParam(), name);
        }

        /// The id of the variable the test adds at `place`, counted from 0 among those it adds to a model of
        /// `new_model`.
        ///
        /// @param place The place of the variable among the test's own.
        /// @return Its id.
        [[nodiscard]] static VariableId variable_id(const std::size_t place)
        {
            return VariableId{variables_given_before(GetParam()) + place};
        }

        /// The id of the constraint the test adds at `place`, as `variable_id`.
        ///
        /// @param place The place of the constraint among the test's own.
        /// @return Its id.
        [[nodiscard]] static ConstraintId constraint_id(const std::size_t place)
        {
            return ConstraintId{constraints_given_before(GetParam()) + place};
        }

        /// The name of a text file the test writes, one per history, as `file_name_of` gives it.
        ///
        /// @param stem The name of the file the test means.
        /// @return The name of the file.
        [[nodiscard]] static std::string file_name(const std::string_view stem)
        {
            return file_name_of(stem, GetParam());
        }

        /// The number of variables a model of `new_model` has given before the test adds its own.
        ///
        /// @return The count.
        [[nodiscard]] static std::size_t variables_before()
        {
            return variables_given_before(GetParam());
        }

        /// The number of constraints a model of `new_model` has given before the test adds its own.
        ///
        /// @return The count.
        [[nodiscard]] static std::size_t constraints_before()
        {
            return constraints_given_before(GetParam());
        }
    };
} // namespace hylix::testing

#endif // HYLIX_TESTING_MODEL_HISTORY_H_14FC2A0C_CF28_4F14_A4B3_CD74547EDE72
