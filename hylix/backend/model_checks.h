// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the model's compiled half checks in more than one of its files, written once: the place of the first element
/// of a range that breaks a condition, `first_where`; the first variable of an expression that is not the model's,
/// `first_dead_variable`; the place of the first id of a list that is not the model's, `first_dead_id`, and the first
/// id a list names twice, `first_id_twice`; the bounds of a row once a constant is moved into them, `MovedBounds`;
/// and the checks of a merged row's coefficients with the text of their failure.
///
/// Every function here serves a check: it is called inside a `DCHECK`'s condition or message, so a build without
/// assertions calls none of them. The ones that build text are cold and never inlined.
///
/// The file uses `backend.h` and `position_table.h` of the backend, `row_buffer.h`, `bounds.h`, `number.h`,
/// `typed_index.h`, `positions.h`, `repeated_index.h` and `attributes.h` of the library, and Abseil's checks and
/// printing. The model's compiled files use it.

#ifndef HYLIX_BACKEND_MODEL_CHECKS_H_947C98C7_3AFC_4930_999F_4D1536622ECB
#define HYLIX_BACKEND_MODEL_CHECKS_H_947C98C7_3AFC_4930_999F_4D1536622ECB

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/position_table.h"
#include "hylix/constraint/bounds.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/repeated_index.h"
#include "hylix/model/row_buffer.h"

namespace hylix
{
    /// The place of the first element of `range` that `breaks` holds of. `O(range)`.
    ///
    /// @tparam Range The type of the range.
    /// @tparam Predicate The type of the condition.
    /// @param range The range.
    /// @param breaks The condition an element breaks a rule by.
    /// @return The place; absent where no element breaks it.
    template<typename Range, typename Predicate>
        requires(std::ranges::random_access_range<const Range> &&
                 std::predicate<const Predicate&, std::ranges::range_reference_t<const Range>>)
    [[nodiscard]] std::optional<std::size_t> first_where(const Range& range, const Predicate breaks)
    {
        const auto found = std::ranges::find_if(range, breaks);
        if (found == std::ranges::end(range))
        {
            return std::nullopt;
        }
        // Exact: an iterator found in a range lies at or after its start.
        return static_cast<std::size_t>(std::ranges::distance(std::ranges::begin(range), found));
    }

    /// The first variable of `terms` that is not live in `columns`. `O(terms)`.
    ///
    /// @param columns The model's table of variables.
    /// @param terms The terms of an expression, as appended.
    /// @return The variable; absent where every one is live.
    [[nodiscard]] inline std::optional<VariableId> first_dead_variable(const PositionTable<VariableId, Column>& columns,
                                                                       const std::span<const BufferedTerm> terms)
    {
        const std::optional<std::size_t> place = first_where(terms, [&columns](const BufferedTerm& term)
        {
            return !columns.is_live(term.variable);
        });
        if (!place.has_value())
        {
            return std::nullopt;
        }
        DCHECK(*place < terms.size()) << "a place found, " << *place << ", should lie within the " << terms.size()
                                      << " terms";
        return terms[*place].variable;
    }

    /// The place of the first id of `ids` that is not live in `table`. `O(ids)`.
    ///
    /// @tparam I The type of the ids.
    /// @tparam P The type of the positions.
    /// @param table The model's table of the ids' kind.
    /// @param ids The ids.
    /// @return The place; absent where every id is live.
    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    [[nodiscard]] std::optional<std::size_t> first_dead_id(const PositionTable<I, P>& table,
                                                           const std::span<const I> ids)
    {
        return first_where(ids, [&table](const I id)
        {
            return !table.is_live(id);
        });
    }

    /// The id of `ids` that stands a second time first. `O(ids log ids)`, and it allocates; called only inside a
    /// check.
    ///
    /// @tparam I The type of the ids.
    /// @param ids The ids.
    /// @return The id; absent where none stands twice.
    template<typename I>
        requires(Index<I>)
    [[nodiscard]] std::optional<I> first_id_twice(const std::span<const I> ids)
    {
        std::vector<IndexPlace<I>> scratch;
        const std::optional<RepeatedIndex<I>> repeated = first_repeated_index(ids, scratch);
        if (!repeated.has_value())
        {
            return std::nullopt;
        }
        return repeated->index;
    }

    /// The bounds of a row once its constant is moved into them, computed before they are checked, so that a check
    /// can report a bound before `Bounds::shifted` would. Plain data.
    struct MovedBounds
    {
        /// The lower bound less the constant.
        double lower;
        /// The upper bound less the constant.
        double upper;
    };

    /// `bounds` less `constant`, as plain numbers.
    ///
    /// @param bounds The bounds.
    /// @param constant The constant moved into them.
    /// @return The bounds less the constant.
    [[nodiscard]] inline MovedBounds moved_bounds(const Bounds bounds, const double constant)
    {
        return MovedBounds{
            .lower = bounds.lower() - constant,
            .upper = bounds.upper() - constant,
        };
    }

    /// Whether every merged coefficient of `row` is finite.
    ///
    /// @param row The merged row.
    /// @return `true` where none is infinite or NaN.
    [[nodiscard]] inline bool has_finite_values(const AssembledRow& row)
    {
        return std::ranges::all_of(row.values, [](const double value)
        {
            return is_finite(value);
        });
    }

    /// Whether every merged coefficient of `row` is below `limit` in size.
    ///
    /// @param row The merged row.
    /// @param limit The limit.
    /// @return `true` where every coefficient is.
    [[nodiscard]] inline bool has_values_below(const AssembledRow& row, const double limit)
    {
        return std::ranges::all_of(row.values, [limit](const double value)
        {
            return -limit < value && value < limit;
        });
    }

    /// The first merged coefficient of `row` that `is_wrong` holds of, with its variable, as `variable 3 is inf`.
    /// Cold: it builds the text of a failed check.
    ///
    /// @tparam Predicate The type of the condition.
    /// @param model The backend, which knows the variable at each column.
    /// @param row The merged row.
    /// @param is_wrong The condition.
    /// @return The text; `no such entry` where none is wrong.
    template<typename Predicate>
        requires(std::predicate<const Predicate&, double>)
    HYLIX_COLD HYLIX_NOINLINE std::string first_entry_where(const Backend& model, const AssembledRow& row,
                                                            const Predicate is_wrong)
    {
        const std::optional<std::size_t> entry = first_where(row.values, is_wrong);
        if (!entry.has_value())
        {
            return "no such entry";
        }
        DCHECK(*entry < row.values.size())
            << "an entry found, " << *entry << ", should lie within the " << row.values.size() << " of the row";
        return absl::StrCat(model.variable_of_entry(*entry), " is ", row.values[*entry]);
    }

    /// The first merged coefficient of `row` that is not finite, as `variable 3 is inf`. Cold.
    ///
    /// @param model The backend.
    /// @param row The merged row.
    /// @return The text.
    HYLIX_COLD HYLIX_NOINLINE inline std::string first_non_finite_entry(const Backend& model, const AssembledRow& row)
    {
        return first_entry_where(model, row, [](const double value)
        {
            return !is_finite(value);
        });
    }

    /// The first merged coefficient of `row` whose size reaches `limit`, as `variable 3 is 2e+15`. Cold.
    ///
    /// @param model The backend.
    /// @param row The merged row.
    /// @param limit The limit.
    /// @return The text.
    HYLIX_COLD HYLIX_NOINLINE inline std::string first_entry_at_least(const Backend& model, const AssembledRow& row,
                                                                      const double limit)
    {
        return first_entry_where(model, row, [limit](const double value)
        {
            return !(-limit < value && value < limit);
        });
    }
} // namespace hylix

#endif // HYLIX_BACKEND_MODEL_CHECKS_H_947C98C7_3AFC_4930_999F_4D1536622ECB
