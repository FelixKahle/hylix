// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Removing variables and constraints from a model: the checks of the ids, in the name of `Model::remove`, and the
// one call into the backend that removes them from HiGHS and rewrites the tables.

#include <cstddef>
#include <optional>
#include <span>

#include "absl/log/check.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/model_checks.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"

namespace hylix
{
    void Model::remove(const Variable variable)
    {
        const VariableId id = variable.id();
        remove_variables(std::span<const VariableId>(&id, 1));
    }

    void Model::remove(const ConstraintId constraint)
    {
        remove_constraints(std::span<const ConstraintId>(&constraint, 1));
    }

    void Model::remove_variables(const std::span<const VariableId> variables)
    {
        Backend& model = backend();
        DCHECK(!first_dead_id(model.columns(), variables).has_value())
            << "called `Model::remove` with " << variables[first_dead_id(model.columns(), variables).value_or(0)]
            << ", " << model.columns().why_not_live(variables[first_dead_id(model.columns(), variables).value_or(0)]);
        DCHECK(!first_id_twice(variables).has_value())
            << "called `Model::remove` with " << first_id_twice(variables).value_or(VariableId{}) << " named twice";
        DCHECK(variables.empty() || model.open_batch_count() == 0)
            << "called `Model::remove` with " << variables.front()
            << " inside a plural add of constraints, whose rows gathered so far name columns by where they stand";

        model.remove_columns(variables);
    }

    void Model::remove_constraints(const std::span<const ConstraintId> constraints)
    {
        Backend& model = backend();
        DCHECK(!first_dead_id(model.rows(), constraints).has_value())
            << "called `Model::remove` with " << constraints[first_dead_id(model.rows(), constraints).value_or(0)]
            << ", " << model.rows().why_not_live(constraints[first_dead_id(model.rows(), constraints).value_or(0)]);
        DCHECK(!first_id_twice(constraints).has_value())
            << "called `Model::remove` with " << first_id_twice(constraints).value_or(ConstraintId{}) << " named twice";

        model.remove_rows(constraints);
    }
} // namespace hylix
