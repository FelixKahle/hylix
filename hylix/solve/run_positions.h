// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Where each variable and each constraint stood in HiGHS when a model was solved: `RunPositions`, which a solution
/// reads a value's place through, inline.
///
/// A model keeps, per id, the position of its element in HiGHS. A solution views that column, as it stood at the
/// run, beside HiGHS's arrays of the point, so that `solution[x]` is two loads, each behind its check: the column of
/// the variable, and the value at the column. The lookup itself is `IdPositions`, one for the variables and one for
/// the constraints.
///
/// The file uses `id_positions.h`, `positions.h`, `typed_index.h` and `attributes.h` of the library, and Abseil's
/// checks. The solutions use it.

#ifndef HYLIX_SOLVE_RUN_POSITIONS_H_90E31780_38AF_4591_8403_967A53C8FA60
#define HYLIX_SOLVE_RUN_POSITIONS_H_90E31780_38AF_4591_8403_967A53C8FA60

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>

#include "absl/log/check.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/id_positions.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    /// The position of each variable and each constraint of a model in HiGHS, by id, as they stood at a run: two
    /// views of the model's own columns. Copyable, four words.
    ///
    /// @invariant It views the model's columns of positions by id, owned by the model's backend: element `i` is the
    ///     position of the element of the id `i`, or -1 where it was removed. They must not be changed or destroyed
    ///     while it is read: a variable or a constraint added or removed, or the model ended, ends the view.
    class RunPositions
    {
    public:
        /// The view of `columns` and `rows`.
        ///
        /// @param columns The column of each variable, by id; -1 for a removed one.
        /// @param rows The row of each constraint, by id; -1 for a removed one.
        constexpr RunPositions(const std::span<const std::int32_t> columns, const std::span<const std::int32_t> rows)
            : columns_(columns)
            , rows_(rows)
        {
        }

        /// The number of variables the model had given when it was solved, the removed ones among them.
        ///
        /// @return The count.
        [[nodiscard]] constexpr std::size_t given_variable_count() const
        {
            return columns_.given_count();
        }

        /// Whether `variable` was live when the model was solved. Total.
        ///
        /// @param variable The id.
        /// @return `true` where the model had given it and not removed it.
        [[nodiscard]] constexpr bool is_live(const VariableId variable) const
        {
            return columns_.is_live(variable);
        }

        /// Whether `constraint` was live when the model was solved. Total.
        ///
        /// @param constraint The id.
        /// @return `true` where the model had given it and not removed it.
        [[nodiscard]] constexpr bool is_live(const ConstraintId constraint) const
        {
            return rows_.is_live(constraint);
        }

        /// Why `variable` was not live, as the end of the message of a failed check. Cold.
        ///
        /// @param variable The id.
        /// @return The text `IdPositions::why_not_live` gives.
        [[nodiscard]] HYLIX_COLD HYLIX_NOINLINE std::string why_not_live(const VariableId variable) const
        {
            return columns_.why_not_live(variable);
        }

        /// Why `constraint` was not live, as the end of the message of a failed check. Cold.
        ///
        /// @param constraint The id.
        /// @return The text `IdPositions::why_not_live` gives.
        [[nodiscard]] HYLIX_COLD HYLIX_NOINLINE std::string why_not_live(const ConstraintId constraint) const
        {
            return rows_.why_not_live(constraint);
        }

        /// The column `variable` stood at.
        ///
        /// @param variable The id.
        /// @return Its column in HiGHS.
        /// @pre `variable` was live when the model was solved.
        [[nodiscard]] constexpr Column position_of(const VariableId variable) const
        {
            DCHECK(is_live(variable)) << "called `RunPositions::position_of` with " << variable << ", "
                                      << why_not_live(variable);

            return columns_.position_of(variable);
        }

        /// The row `constraint` stood at.
        ///
        /// @param constraint The id.
        /// @return Its row in HiGHS.
        /// @pre `constraint` was live when the model was solved.
        [[nodiscard]] constexpr Row position_of(const ConstraintId constraint) const
        {
            DCHECK(is_live(constraint)) << "called `RunPositions::position_of` with " << constraint << ", "
                                        << why_not_live(constraint);

            return rows_.position_of(constraint);
        }

    private:
        /// The column of each variable, by id.
        IdPositions<VariableId, Column> columns_;
        /// The row of each constraint, by id.
        IdPositions<ConstraintId, Row> rows_;
    };

    static_assert(std::is_trivially_copyable_v<RunPositions>);
} // namespace hylix

#endif // HYLIX_SOLVE_RUN_POSITIONS_H_90E31780_38AF_4591_8403_967A53C8FA60
