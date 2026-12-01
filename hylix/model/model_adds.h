// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The bodies of the adds of `Model` that are templates or inline: variables alone, in an array or in a map, binaries,
/// and constraints alone or many in one call into HiGHS; and of the private members they are built from: the spec
/// of a binary, the count of a range, the gathering of a block of rows, and the naming of a grid and of a map.
///
/// It is a part of `model.h`, which includes it after the class and is the one file that does: each member is declared
/// in the class, with its contract, and defined here. It uses `model.h` and what the class uses.

#ifndef HYLIX_MODEL_MODEL_ADDS_H_428A0D6C_2654_49CB_9C60_85AB17E00C21
#define HYLIX_MODEL_MODEL_ADDS_H_428A0D6C_2654_49CB_9C60_85AB17E00C21

#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/collection/handle.h"
#include "hylix/collection/keyed.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/block_names.h"
#include "hylix/model/model.h"
#include "hylix/model/projections.h"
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
    template<typename Name>
        requires(std::convertible_to<const Name&, std::string_view>)
    Variable Model::add_variable(const Name& name)
    {
        return add_variable(VariableSpec{}, std::string_view(name));
    }

    template<std::size_t kRank>
        requires(kRank >= 1)
    VariableArray<kRank> Model::add_variables(const Extents<kRank> extents, const VariableSpec& spec,
                                              const std::optional<std::string_view> name)
    {
        DCHECK(extents.size() <= variable_room().free) << "called `Model::add_variables` with " << extents.size()
                                                       << " variables, which take the count of variables from "
                                                       << variable_room().given << " past " << variable_room().last();

        const IdBlock<VariableId> block = add_variable_block(extents.size(), spec);
        name_grid(block, extents, name);
        return VariableArray<kRank>(block, extents);
    }

    template<std::size_t kRank, typename Name>
        requires(kRank >= 1 && std::convertible_to<const Name&, std::string_view>)
    VariableArray<kRank> Model::add_variables(const Extents<kRank> extents, const Name& name)
    {
        return add_variables(extents, VariableSpec{}, std::optional<std::string_view>(std::string_view(name)));
    }

    template<std::size_t kRank>
        requires(kRank >= 1)
    BinaryArray<kRank> Model::add_binaries(const Extents<kRank> extents, const std::optional<std::string_view> name)
    {
        DCHECK(extents.size() <= variable_room().free) << "called `Model::add_binaries` with " << extents.size()
                                                       << " variables, which take the count of variables from "
                                                       << variable_room().given << " past " << variable_room().last();

        const IdBlock<VariableId> block = add_variable_block(extents.size(), binary_spec());
        name_grid(block, extents, name);
        return BinaryArray<kRank>(block, extents);
    }

    template<typename Keys>
        requires(KeyRange<Keys>)
    VariableMap<KeyOf<Keys>> Model::add_variables(Keys&& keys, const VariableSpec& spec)
    {
        const std::size_t count = count_of(keys);
        DCHECK(count <= variable_room().free)
            << "called `Model::add_variables` with " << count << " variables, which take the count of variables from "
            << variable_room().given << " past " << variable_room().last();

        const IdBlock<VariableId> block = add_variable_block(count, spec);
        return VariableMap<KeyOf<Keys>>(block, std::forward<Keys>(keys));
    }

    template<typename Keys>
        requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>>)
    VariableMap<KeyOf<Keys>> Model::add_variables(Keys&& keys, const VariableSpec& spec, const std::string_view name)
    {
        VariableMap<KeyOf<Keys>> map = add_variables(std::forward<Keys>(keys), spec);
        name_map(map, name);
        return map;
    }

    template<typename Keys, typename Name>
        requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>> && std::convertible_to<const Name&, std::string_view>)
    VariableMap<KeyOf<Keys>> Model::add_variables(Keys&& keys, const Name& name)
    {
        return add_variables(std::forward<Keys>(keys), VariableSpec{}, std::string_view(name));
    }

    template<typename Keys, typename Projection>
        requires(KeyRange<Keys> && SpecProjection<Projection, KeyOf<Keys>>)
    VariableMap<KeyOf<Keys>> Model::add_variables(Keys&& keys, Projection spec_of_key)
    {
        const std::size_t count = count_of(keys);
        DCHECK(count <= variable_room().free)
            << "called `Model::add_variables` with " << count << " variables, which take the count of variables from "
            << variable_room().given << " past " << variable_room().last();

        std::vector<VariableSpec> specs;
        specs.reserve(count);
        for (auto&& key : keys)
        {
            const KeyOf<Keys>& held = key;
            specs.push_back(std::invoke(spec_of_key, held));
        }
        const IdBlock<VariableId> block = add_variable_block(specs);
        return VariableMap<KeyOf<Keys>>(block, std::forward<Keys>(keys));
    }

    template<typename Keys, typename Projection>
        requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>> && SpecProjection<Projection, KeyOf<Keys>>)
    VariableMap<KeyOf<Keys>> Model::add_variables(Keys&& keys, Projection spec_of_key, const std::string_view name)
    {
        VariableMap<KeyOf<Keys>> map = add_variables(std::forward<Keys>(keys), std::move(spec_of_key));
        name_map(map, name);
        return map;
    }

    template<typename Keys>
        requires(KeyRange<Keys>)
    BinaryMap<KeyOf<Keys>> Model::add_binaries(Keys&& keys)
    {
        const std::size_t count = count_of(keys);
        DCHECK(count <= variable_room().free)
            << "called `Model::add_binaries` with " << count << " variables, which take the count of variables from "
            << variable_room().given << " past " << variable_room().last();

        const IdBlock<VariableId> block = add_variable_block(count, binary_spec());
        return BinaryMap<KeyOf<Keys>>(block, std::forward<Keys>(keys));
    }

    template<typename Keys>
        requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>>)
    BinaryMap<KeyOf<Keys>> Model::add_binaries(Keys&& keys, const std::string_view name)
    {
        BinaryMap<KeyOf<Keys>> map = add_binaries(std::forward<Keys>(keys));
        name_map(map, name);
        return map;
    }

    template<typename C>
        requires(Constraint<C>)
    ConstraintId Model::add_constraint(const C& constraint, const std::optional<std::string_view> name)
    {
        row_.clear();
        constraint.expression().append_to(row_, 1.0);
        return add_row(row_, constraint.bounds(), name);
    }

    inline ConstraintId Model::add_constraint(const Bounds bounds, const std::optional<std::string_view> name)
    {
        row_.clear();
        return add_row(row_, bounds, name);
    }

    template<typename Range, typename Projection>
        requires(std::ranges::input_range<Range> &&
                 ElementProjection<Projection, std::ranges::range_reference_t<Range>>)
    IdBlock<ConstraintId> Model::add_constraints(Range&& range, Projection constraint_of)
    {
        if constexpr (std::ranges::sized_range<Range>)
        {
            DCHECK(std::ranges::size(range) <= constraint_room().free)
                << "called `Model::add_constraints` with " << std::ranges::size(range)
                << " constraints, which take the count of constraints from " << constraint_room().given << " past "
                << constraint_room().last();
        }

        return gather_block(range, constraint_of);
    }

    template<typename Range, typename Projection>
        requires(std::ranges::forward_range<Range> && NameableKey<std::ranges::range_value_t<Range>> &&
                 ElementProjection<Projection, std::ranges::range_reference_t<Range>>)
    IdBlock<ConstraintId> Model::add_constraints(Range&& range, Projection constraint_of, const std::string_view name)
    {
        const IdBlock<ConstraintId> block = add_constraints(range, std::move(constraint_of));

        if (!name.empty())
        {
            std::string text;
            std::size_t place = 0;
            for (auto&& element : range)
            {
                const std::ranges::range_value_t<Range>& held = element;
                write_key_name(text, name, held);
                pass_name(block[place], text);
                ++place;
            }
        }
        return block;
    }

    template<std::size_t kRank, typename Projection>
        requires(kRank >= 1 && IndicesProjection<Projection, kRank>)
    ConstraintArray<kRank> Model::add_constraints(const Extents<kRank> extents, Projection constraint_of,
                                                  const std::optional<std::string_view> name)
    {
        DCHECK(extents.size() <= constraint_room().free)
            << "called `Model::add_constraints` with " << extents.size()
            << " constraints, which take the count of constraints from " << constraint_room().given << " past "
            << constraint_room().last();

        const ExtentsIndices<kRank> indices = extents.indices();
        auto constraint_at = [&constraint_of](const std::array<std::size_t, kRank>& place)
        {
            return std::apply(constraint_of, place);
        };
        const IdBlock<ConstraintId> block = gather_block(indices, constraint_at);
        name_grid(block, extents, name);
        return ConstraintArray<kRank>(block, extents);
    }

    template<typename Keys, typename Projection>
        requires(KeyRange<Keys> && ElementProjection<Projection, const KeyOf<Keys>&>)
    ConstraintMap<KeyOf<Keys>> Model::add_constraints_by_key(Keys&& keys, Projection constraint_of)
    {
        const std::size_t count = count_of(keys);
        DCHECK(count <= constraint_room().free) << "called `Model::add_constraints_by_key` with " << count
                                                << " constraints, which take the count of constraints from "
                                                << constraint_room().given << " past " << constraint_room().last();

        auto constraint_of_key = [&constraint_of](const KeyOf<Keys>& key)
        {
            return std::invoke(constraint_of, key);
        };
        const IdBlock<ConstraintId> block = gather_block(keys, constraint_of_key);
        return ConstraintMap<KeyOf<Keys>>(block, std::forward<Keys>(keys));
    }

    template<typename Keys, typename Projection>
        requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>> && ElementProjection<Projection, const KeyOf<Keys>&>)
    ConstraintMap<KeyOf<Keys>> Model::add_constraints_by_key(Keys&& keys, Projection constraint_of,
                                                             const std::string_view name)
    {
        ConstraintMap<KeyOf<Keys>> map = add_constraints_by_key(std::forward<Keys>(keys), std::move(constraint_of));
        name_map(map, name);
        return map;
    }

    inline VariableSpec Model::binary_spec()
    {
        return VariableSpec{
            .bounds = Bounds::between(0.0, 1.0),
            .type = VariableType::kInteger,
        };
    }

    template<typename Keys>
        requires(std::ranges::forward_range<Keys>)
    std::size_t Model::count_of(Keys& keys)
    {
        const auto count = std::ranges::distance(keys);
        // Exact: the distance from the start of a range to its end is not negative.
        return static_cast<std::size_t>(count);
    }

    template<typename Range, typename Projection>
        requires(std::ranges::input_range<Range> &&
                 ElementProjection<Projection, std::ranges::range_reference_t<Range>>)
    IdBlock<ConstraintId> Model::gather_block(Range& range, Projection& constraint_of)
    {
        open_batch();
        for (auto&& element : range)
        {
            const auto constraint = std::invoke(constraint_of, std::forward<decltype(element)>(element));
            // Appended after the projection returns, which may itself have used the buffer.
            row_.clear();
            if constexpr (std::same_as<std::remove_cvref_t<decltype(constraint)>, Bounds>)
            {
                gather_row(row_, constraint);
            }
            else
            {
                constraint.expression().append_to(row_, 1.0);
                gather_row(row_, constraint.bounds());
            }
        }
        return close_batch();
    }

    template<typename I, std::size_t kRank>
        requires(Index<I> && kRank >= 1)
    void Model::name_grid(const IdBlock<I> block, const Extents<kRank>& extents,
                          const std::optional<std::string_view> base)
    {
        if (!base.has_value() || base->empty())
        {
            return;
        }

        std::string text;
        std::size_t place = 0;
        for (const std::array<std::size_t, kRank>& indices : extents.indices())
        {
            write_element_name(text, *base, indices);
            pass_name(block[place], text);
            ++place;
        }
    }

    template<typename H, typename Key>
        requires(Handle<H> && MapKey<Key> && NameableKey<Key>)
    void Model::name_map(const Keyed<H, Key>& map, const std::string_view base)
    {
        if (base.empty())
        {
            return;
        }

        std::string text;
        for (const auto& [key, handle] : map.entries())
        {
            write_key_name(text, base, key);
            pass_name(id_of(handle), text);
        }
    }
} // namespace hylix

#endif // HYLIX_MODEL_MODEL_ADDS_H_428A0D6C_2654_49CB_9C60_85AB17E00C21
