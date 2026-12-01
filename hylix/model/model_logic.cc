// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The least and the greatest value of an expression, worked out from the bounds HiGHS holds: the expression merged
// through the backend's accumulator, as a row is merged, so that the ends and the row an indicator writes are of the
// same sums; the first merged coefficient beyond a limit, which `add_indicator` refuses and the checks name; and the
// text of a row the model holds, read from HiGHS.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HighsLp.h"

#include "hylix/backend/backend.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/model/model.h"
#include "hylix/model/row_buffer.h"

namespace hylix
{
    namespace
    {
        // The column at `entry` of `merged`, as a position.
        std::size_t column_at(const AssembledRow& merged, const std::size_t entry)
        {
            DCHECK(entry < merged.columns.size() && entry < merged.values.size())
                << "an entry, " << entry << ", should lie within the " << merged.columns.size()
                << " columns and values of a merged row";
            const std::int32_t column = merged.columns[entry];
            DCHECK(column >= 0) << "a column of a merged row, " << column << ", should not be negative";

            // Exact: not negative, by the check above.
            return static_cast<std::size_t>(column);
        }
    } // namespace

    Model::ActivityExtremes Model::activity_of(const RowBuffer& row) const
    {
        const Backend& model = backend();
        const AssembledRow merged = model.assemble(row.terms());
        const HighsLp& lp = model.highs().getLp();
        ActivityExtremes extremes{
            .least = 0.0,
            .greatest = 0.0,
            .unbounded_below_by = std::nullopt,
            .unbounded_above_by = std::nullopt,
        };
        for (std::size_t entry = 0; entry < merged.columns.size(); ++entry)
        {
            const std::size_t column = column_at(merged, entry);
            DCHECK(column < lp.col_lower_.size() && column < lp.col_upper_.size())
                << "the column " << column << " should have bounds among the " << lp.col_lower_.size() << " held";
            const double coefficient = merged.values[entry];
            const bool positive = coefficient > 0.0;
            const double toward_least = positive ? lp.col_lower_[column] : lp.col_upper_[column];
            const double toward_greatest = positive ? lp.col_upper_[column] : lp.col_lower_[column];

            if (is_finite(toward_least))
            {
                extremes.least += coefficient * toward_least;
            }
            else if (!extremes.unbounded_below_by.has_value())
            {
                extremes.unbounded_below_by = model.columns().id_at(Column{column});
            }
            if (is_finite(toward_greatest))
            {
                extremes.greatest += coefficient * toward_greatest;
            }
            else if (!extremes.unbounded_above_by.has_value())
            {
                extremes.unbounded_above_by = model.columns().id_at(Column{column});
            }
        }

        // The constant last, as an evaluation adds it after the terms.
        extremes.least = extremes.unbounded_below_by.has_value() ? -kInfinity : extremes.least + row.constant();
        extremes.greatest = extremes.unbounded_above_by.has_value() ? kInfinity : extremes.greatest + row.constant();
        return extremes;
    }

    std::optional<BufferedTerm> Model::first_merged_at_least(const RowBuffer& row, const double limit) const
    {
        const Backend& model = backend();
        const AssembledRow merged = model.assemble(row.terms());
        for (std::size_t entry = 0; entry < merged.columns.size(); ++entry)
        {
            const std::size_t column = column_at(merged, entry);
            const double coefficient = merged.values[entry];
            if (!(std::abs(coefficient) < limit))
            {
                return BufferedTerm{
                    .variable = model.columns().id_at(Column{column}),
                    .coefficient = coefficient,
                };
            }
        }
        return std::nullopt;
    }

    std::string Model::describe(const ConstraintId constraint) const
    {
        const Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::describe` with " << constraint << ", " << model.rows().why_not_live(constraint);

        std::vector<Entry<Column>> entries;
        model.read_row(model.rows().position_of(constraint), entries);
        LinExpr expression;
        for (const Entry<Column>& entry : entries)
        {
            expression += entry.value * Variable(model.columns().id_at(entry.id));
        }
        return describe(within(expression, bounds(constraint)));
    }
} // namespace hylix
