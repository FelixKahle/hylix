// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The bodies of the matrix members of `Model` that are templates: a variable added with its column, and the row of a
/// constraint replaced by an expression.
///
/// It is a part of `model.h`, which includes it after the class and is the one file that does: each member is declared
/// in the class, with its contract, and defined here. It uses `model.h` and what the class uses.

#ifndef HYLIX_MODEL_MODEL_MATRIX_H_D312485E_300F_42BD_9A8E_E5F161C7B4BA
#define HYLIX_MODEL_MODEL_MATRIX_H_D312485E_300F_42BD_9A8E_E5F161C7B4BA

#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <vector>

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/model/model.h"
#include "hylix/model/row_buffer.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/solution.h"

namespace hylix
{
    template<typename Entries>
        requires(std::ranges::input_range<Entries> &&
                 std::convertible_to<std::ranges::range_reference_t<Entries>, Entry<ConstraintId>>)
    Variable Model::add_variable(const VariableSpec& spec, Entries&& entries,
                                 const std::optional<std::string_view> name)
    {
        if constexpr (std::ranges::contiguous_range<Entries> && std::ranges::sized_range<Entries> &&
                      std::same_as<std::ranges::range_value_t<Entries>, Entry<ConstraintId>>)
        {
            return add_column(spec, std::span<const Entry<ConstraintId>>(entries), name);
        }
        else
        {
            column_.clear();
            for (auto&& element : entries)
            {
                column_.push_back(element);
            }
            return add_column(spec, column_, name);
        }
    }

    template<typename E>
        requires(LinearExpression<E>)
    void Model::replace_row(const ConstraintId constraint, const E& expression)
    {
        row_.clear();
        expression.append_to(row_, 1.0);
        replace_row_terms(constraint, row_);
    }
} // namespace hylix

#endif // HYLIX_MODEL_MODEL_MATRIX_H_D312485E_300F_42BD_9A8E_E5F161C7B4BA
