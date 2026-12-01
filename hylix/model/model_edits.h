// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The bodies of the edits of `Model` that are templates or inline: the objective set from an expression, the bounds of
/// many variables or constraints set in one call, with the changes they are gathered into, and the removal of many.
///
/// It is a part of `model.h`, which includes it after the class and is the one file that does: each member is declared
/// in the class, with its contract, and defined here. It uses `model.h` and what the class uses.

#ifndef HYLIX_MODEL_MODEL_EDITS_H_1AF44A30_6F6B_42D8_A60D_62555924ADB9
#define HYLIX_MODEL_MODEL_EDITS_H_1AF44A30_6F6B_42D8_A60D_62555924ADB9

#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "hylix/constraint/bounds.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/row_buffer.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/solution.h"

namespace hylix
{
    template<typename E>
        requires(LinearExpression<E>)
    void Model::minimize(const E& expression)
    {
        set_objective(ObjectiveSense::kMinimize, expression);
    }

    template<typename E>
        requires(LinearExpression<E>)
    void Model::maximize(const E& expression)
    {
        set_objective(ObjectiveSense::kMaximize, expression);
    }

    template<typename E>
        requires(LinearExpression<E>)
    void Model::set_objective(const ObjectiveSense sense, const E& expression)
    {
        row_.clear();
        expression.append_to(row_, 1.0);
        replace_objective(row_, sense);
    }

    template<typename Variables, typename BoundsRange>
        requires(std::ranges::input_range<Variables> &&
                 std::convertible_to<std::ranges::range_reference_t<Variables>, Variable> &&
                 std::ranges::input_range<BoundsRange> &&
                 std::convertible_to<std::ranges::range_reference_t<BoundsRange>, Bounds>)
    void Model::set_bounds(Variables&& variables, BoundsRange&& bounds)
    {
        static_cast<void>(backend());

        set_bounds_of(changes_of<VariableId>(variables, bounds, [](const Variable variable)
        {
            return variable.id();
        }));
    }

    template<typename Constraints, typename BoundsRange>
        requires(std::ranges::input_range<Constraints> &&
                 std::convertible_to<std::ranges::range_reference_t<Constraints>, ConstraintId> &&
                 std::ranges::input_range<BoundsRange> &&
                 std::convertible_to<std::ranges::range_reference_t<BoundsRange>, Bounds>)
    void Model::set_bounds(Constraints&& constraints, BoundsRange&& bounds)
    {
        static_cast<void>(backend());

        set_bounds_of(changes_of<ConstraintId>(constraints, bounds, [](const ConstraintId constraint)
        {
            return constraint;
        }));
    }

    template<typename Variables>
        requires(std::ranges::input_range<Variables> &&
                 (std::convertible_to<std::ranges::range_reference_t<Variables>, Variable> ||
                  std::same_as<std::remove_cvref_t<std::ranges::range_reference_t<Variables>>, VariableId>) &&
                 !std::convertible_to<std::ranges::range_reference_t<Variables>, ConstraintId>)
    void Model::remove(Variables&& variables)
    {
        std::vector<VariableId> ids;
        if constexpr (std::ranges::sized_range<Variables>)
        {
            ids.reserve(std::ranges::size(variables));
        }
        for (auto&& variable : variables)
        {
            if constexpr (std::convertible_to<std::ranges::range_reference_t<Variables>, Variable>)
            {
                ids.push_back(Variable(std::forward<decltype(variable)>(variable)).id());
            }
            else
            {
                ids.push_back(variable);
            }
        }
        remove_variables(ids);
    }

    inline void Model::remove(std::initializer_list<Variable> variables)
    {
        remove(std::span<const Variable>(variables.begin(), variables.size()));
    }

    inline void Model::remove(std::initializer_list<ConstraintId> constraints)
    {
        remove_constraints(std::span<const ConstraintId>(constraints.begin(), constraints.size()));
    }

    template<typename Constraints>
        requires(std::ranges::input_range<Constraints> &&
                 std::convertible_to<std::ranges::range_reference_t<Constraints>, ConstraintId> &&
                 !std::convertible_to<std::ranges::range_reference_t<Constraints>, Variable>)
    void Model::remove(Constraints&& constraints)
    {
        std::vector<ConstraintId> ids;
        if constexpr (std::ranges::sized_range<Constraints>)
        {
            ids.reserve(std::ranges::size(constraints));
        }
        for (auto&& constraint : constraints)
        {
            ids.push_back(ConstraintId(std::forward<decltype(constraint)>(constraint)));
        }
        remove_constraints(ids);
    }

    template<typename I, typename Elements, typename BoundsRange, typename IdOfElement>
        requires(Index<I> && std::ranges::input_range<Elements> && std::ranges::input_range<BoundsRange> &&
                 std::invocable<IdOfElement&, std::ranges::range_reference_t<Elements>>)
    std::vector<BoundsChange<I>> Model::changes_of(Elements& elements, BoundsRange& bounds, IdOfElement id_of_element)
    {
        std::vector<BoundsChange<I>> changes;
        auto bound = std::ranges::begin(bounds);
        const auto last_bound = std::ranges::end(bounds);
        std::size_t element_count = 0;
        std::size_t bounds_count = 0;
        for (auto&& element : elements)
        {
            ++element_count;
            if (bound == last_bound)
            {
                continue;
            }
            changes.push_back(BoundsChange<I>{
                .id = std::invoke(id_of_element, std::forward<decltype(element)>(element)),
                .bounds = *bound,
            });
            ++bound;
            ++bounds_count;
        }
        for (; bound != last_bound; ++bound)
        {
            ++bounds_count;
        }
        DCHECK(element_count == bounds_count)
            << "called `Model::set_bounds` with " << element_count << " elements and " << bounds_count << " bounds";

        return changes;
    }
} // namespace hylix

#endif // HYLIX_MODEL_MODEL_EDITS_H_1AF44A30_6F6B_42D8_A60D_62555924ADB9
