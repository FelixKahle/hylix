// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cmath>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "highs/Highs.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/conversions.h"
#include "hylix/backend/highs_status.h"
#include "hylix/backend/model_checks.h"
#include "hylix/backend/position_table.h"
#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/constraint/bounds.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/columnwise_matrix.h"
#include "hylix/matrix/compressed_matrix.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/repeated_index.h"
#include "hylix/matrix/rowwise_matrix.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/row_buffer.h"
#include "hylix/model/variable_spec.h"

namespace hylix
{
    namespace
    {
        // Whether `value` is not below `limit` in size.
        bool at_least(const double value, const double limit)
        {
            return !(-limit < value && value < limit);
        }

        // The place of the first of `values` whose size is not below `limit`; absent where there is none.
        std::optional<std::size_t> first_value_at_least(const std::span<const double> values, const double limit)
        {
            return first_where(values, [limit](const double value)
            {
                return at_least(value, limit);
            });
        }

        // A constraint that stands twice in `entries`; absent where none does. `O(entries log entries)`, and it
        // allocates; called only inside a check.
        std::optional<ConstraintId> first_constraint_twice(const std::span<const Entry<ConstraintId>> entries)
        {
            std::vector<IndexPlace<ConstraintId>> scratch;
            const std::optional<RepeatedIndex<ConstraintId>> repeated =
                first_repeated_index(entries | std::views::transform(&Entry<ConstraintId>::id), scratch);
            if (!repeated.has_value())
            {
                return std::nullopt;
            }
            return repeated->index;
        }

        // The place of the first of `indices` that is not below `count`; absent where there is none.
        template<typename I>
            requires(Index<I>)
        std::optional<std::size_t> first_index_past(const std::span<const I> indices, const std::size_t count)
        {
            return first_where(indices, [count](const I index)
            {
                return index.value() >= count;
            });
        }

        // The place of the first of `bounds` whose lower end is not below `infinite_bound`; absent where none.
        std::optional<std::size_t> first_lower_refused(const std::span<const Bounds> bounds,
                                                       const double infinite_bound)
        {
            return first_where(bounds, [infinite_bound](const Bounds row)
            {
                return !(row.lower() < infinite_bound);
            });
        }

        // The place of the first of `bounds` whose upper end is not above the negative of `infinite_bound`; absent
        // where none.
        std::optional<std::size_t> first_upper_refused(const std::span<const Bounds> bounds,
                                                       const double infinite_bound)
        {
            return first_where(bounds, [infinite_bound](const Bounds row)
            {
                return !(row.upper() > -infinite_bound);
            });
        }

        // The place of the first of `specs` whose objective coefficient is not finite; absent where none.
        std::optional<std::size_t> first_cost_refused(const std::span<const VariableSpec> specs)
        {
            return first_where(specs, [](const VariableSpec& spec)
            {
                return !is_finite(spec.objective);
            });
        }

        // The place of the first of `specs` whose lower bound is not below `infinite_bound`; absent where none.
        std::optional<std::size_t> first_spec_lower_refused(const std::span<const VariableSpec> specs,
                                                            const double infinite_bound)
        {
            return first_where(specs, [infinite_bound](const VariableSpec& spec)
            {
                return !(spec.bounds.lower() < infinite_bound);
            });
        }

        // The place of the first of `specs` whose upper bound is not above the negative of `infinite_bound`; absent
        // where none.
        std::optional<std::size_t> first_spec_upper_refused(const std::span<const VariableSpec> specs,
                                                            const double infinite_bound)
        {
            return first_where(specs, [infinite_bound](const VariableSpec& spec)
            {
                return !(spec.bounds.upper() > -infinite_bound);
            });
        }

        // The bounds of a row or a column once HiGHS scales it, as plain numbers, and whether the bound each came
        // from was finite.
        struct ScaledBounds
        {
            // The new lower bound.
            double lower;
            // The new upper bound.
            double upper;
            // Whether the bound the new lower one came from was finite.
            bool lower_from_finite;
            // Whether the bound the new upper one came from was finite.
            bool upper_from_finite;
        };

        // `bounds` as HiGHS's `scaleRow` leaves them: multiplied by `factor`, and swapped where it is negative.
        ScaledBounds row_bounds_scaled(const Bounds bounds, const double factor)
        {
            const double from_lower = factor > 0.0 ? bounds.lower() : bounds.upper();
            const double from_upper = factor > 0.0 ? bounds.upper() : bounds.lower();
            return ScaledBounds{
                .lower = from_lower * factor,
                .upper = from_upper * factor,
                .lower_from_finite = is_finite(from_lower),
                .upper_from_finite = is_finite(from_upper),
            };
        }

        // `bounds` as HiGHS's `scaleCol` leaves them: divided by `factor`, and swapped where it is negative.
        ScaledBounds column_bounds_scaled(const Bounds bounds, const double factor)
        {
            const double from_lower = factor > 0.0 ? bounds.lower() : bounds.upper();
            const double from_upper = factor > 0.0 ? bounds.upper() : bounds.lower();
            return ScaledBounds{
                .lower = from_lower / factor,
                .upper = from_upper / factor,
                .lower_from_finite = is_finite(from_lower),
                .upper_from_finite = is_finite(from_upper),
            };
        }

        // Whether the scaled lower bound of `scaled` keeps its meaning: one from an infinite bound is infinite, and
        // one from a finite bound stays finite to HiGHS, below `infinite_bound` in size.
        bool keeps_lower(const ScaledBounds& scaled, const double infinite_bound)
        {
            return !scaled.lower_from_finite || (-infinite_bound < scaled.lower && scaled.lower < infinite_bound);
        }

        // Whether the scaled upper bound of `scaled` keeps its meaning, as `keeps_lower`.
        bool keeps_upper(const ScaledBounds& scaled, const double infinite_bound)
        {
            return !scaled.upper_from_finite || (-infinite_bound < scaled.upper && scaled.upper < infinite_bound);
        }

        // Whether the counts of the vectors, of the other side and of the entries of a model made from arrays each
        // stay below the limit of a model's counts.
        bool counts_fit(const std::size_t vectors, const std::size_t others, const std::size_t entries)
        {
            return vectors < kCountLimit && others < kCountLimit && entries < kCountLimit;
        }
    } // namespace

    RowwiseMatrix Model::rowwise()
    {
        return backend().rowwise();
    }

    ColumnwiseMatrix Model::columnwise()
    {
        return backend().columnwise();
    }

    double Model::coefficient(const ConstraintId constraint, const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::coefficient` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::coefficient` with " << variable << ", " << model.columns().why_not_live(variable.id());

        const Row row = model.rows().position_of(constraint);
        const Column column = model.columns().position_of(variable.id());
        double value = 0.0;
        check_read_answered(model.highs().getCoeff(as_highs_index(row.value()), as_highs_index(column.value()), value));
        return value;
    }

    Column Model::column_of(const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::column_of` with " << variable << ", " << model.columns().why_not_live(variable.id());

        return model.columns().position_of(variable.id());
    }

    Column Model::column_of(const VariableId variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable))
            << "called `Model::column_of` with " << variable << ", " << model.columns().why_not_live(variable);

        return model.columns().position_of(variable);
    }

    Variable Model::variable_at(const Column column) const
    {
        const Backend& model = backend();
        DCHECK(column.value() < model.columns().live_count())
            << "called `Model::variable_at` with " << column << ", past the " << model.columns().live_count()
            << " live columns";

        return Variable(model.columns().id_at(column));
    }

    Row Model::row_of(const ConstraintId constraint) const
    {
        const Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::row_of` with " << constraint << ", " << model.rows().why_not_live(constraint);

        return model.rows().position_of(constraint);
    }

    ConstraintId Model::constraint_at(const Row row) const
    {
        const Backend& model = backend();
        DCHECK(row.value() < model.rows().live_count()) << "called `Model::constraint_at` with " << row << ", past the "
                                                        << model.rows().live_count() << " live rows";

        return model.rows().id_at(row);
    }

    IdBlock<ConstraintId> Model::add_constraints(const CompressedRows& rows, const std::span<const Bounds> bounds)
    {
        Backend& model = backend();
        DCHECK(!first_dead_id(model.columns(), rows.indices()).has_value())
            << "called `Model::add_constraints` with "
            << rows.indices()[first_dead_id(model.columns(), rows.indices()).value_or(0)] << " at entry "
            << first_dead_id(model.columns(), rows.indices()).value_or(0) << ", "
            << model.columns().why_not_live(rows.indices()[first_dead_id(model.columns(), rows.indices()).value_or(0)]);
        DCHECK(bounds.size() == rows.vector_count()) << "called `Model::add_constraints` with " << rows.vector_count()
                                                     << " rows and " << bounds.size() << " bounds";
        DCHECK(rows.vector_count() <= constraint_room().free)
            << "called `Model::add_constraints` with " << rows.vector_count()
            << " rows, which take the count of constraints from " << constraint_room().given << " past "
            << constraint_room().last();
        DCHECK(rows.entry_count() <= nonzero_room().free)
            << "called `Model::add_constraints` with " << rows.entry_count()
            << " entries, which take the count of nonzeros from " << nonzero_room().given << " past "
            << nonzero_room().last();
        DCHECK(!first_lower_refused(bounds, model.infinite_bound()).has_value())
            << "called `Model::add_constraints` with the lower bound "
            << bounds[first_lower_refused(bounds, model.infinite_bound()).value_or(0)].lower()
            << " for the row at place " << first_lower_refused(bounds, model.infinite_bound()).value_or(0)
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_upper_refused(bounds, model.infinite_bound()).has_value())
            << "called `Model::add_constraints` with the upper bound "
            << bounds[first_upper_refused(bounds, model.infinite_bound()).value_or(0)].upper()
            << " for the row at place " << first_upper_refused(bounds, model.infinite_bound()).value_or(0)
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_value_at_least(rows.values(), model.large_matrix_value()).has_value())
            << "called `Model::add_constraints` with the value "
            << rows.values()[first_value_at_least(rows.values(), model.large_matrix_value()).value_or(0)]
            << " at entry " << first_value_at_least(rows.values(), model.large_matrix_value()).value_or(0)
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";

        model.open_batch();
        model.gather_rows(rows, bounds);
        return model.close_batch();
    }

    VariableArray<1> Model::add_variables(const CompressedColumns& columns, const std::span<const VariableSpec> specs)
    {
        Backend& model = backend();
        DCHECK(!first_dead_id(model.rows(), columns.indices()).has_value())
            << "called `Model::add_variables` with "
            << columns.indices()[first_dead_id(model.rows(), columns.indices()).value_or(0)] << " at entry "
            << first_dead_id(model.rows(), columns.indices()).value_or(0) << ", "
            << model.rows().why_not_live(columns.indices()[first_dead_id(model.rows(), columns.indices()).value_or(0)]);
        DCHECK(specs.size() == columns.vector_count())
            << "called `Model::add_variables` with " << columns.vector_count() << " columns and " << specs.size()
            << " specs";
        DCHECK(columns.vector_count() <= variable_room().free)
            << "called `Model::add_variables` with " << columns.vector_count()
            << " columns, which take the count of variables from " << variable_room().given << " past "
            << variable_room().last();
        DCHECK(columns.entry_count() <= nonzero_room().free)
            << "called `Model::add_variables` with " << columns.entry_count()
            << " entries, which take the count of nonzeros from " << nonzero_room().given << " past "
            << nonzero_room().last();
        DCHECK(!first_cost_refused(specs).has_value())
            << "called `Model::add_variables` with the objective coefficient "
            << specs[first_cost_refused(specs).value_or(0)].objective << " for the column at place "
            << first_cost_refused(specs).value_or(0);
        DCHECK(!first_spec_lower_refused(specs, model.infinite_bound()).has_value())
            << "called `Model::add_variables` with the lower bound "
            << specs[first_spec_lower_refused(specs, model.infinite_bound()).value_or(0)].bounds.lower()
            << " for the column at place " << first_spec_lower_refused(specs, model.infinite_bound()).value_or(0)
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_spec_upper_refused(specs, model.infinite_bound()).has_value())
            << "called `Model::add_variables` with the upper bound "
            << specs[first_spec_upper_refused(specs, model.infinite_bound()).value_or(0)].bounds.upper()
            << " for the column at place " << first_spec_upper_refused(specs, model.infinite_bound()).value_or(0)
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_value_at_least(columns.values(), model.large_matrix_value()).has_value())
            << "called `Model::add_variables` with the value "
            << columns.values()[first_value_at_least(columns.values(), model.large_matrix_value()).value_or(0)]
            << " at entry " << first_value_at_least(columns.values(), model.large_matrix_value()).value_or(0)
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";

        const IdBlock<VariableId> block = model.add_columns(columns, specs);
        return VariableArray<1>(block, Extents{block.size()});
    }

    Variable Model::add_column(const VariableSpec& spec, const std::span<const Entry<ConstraintId>> entries,
                               const std::optional<std::string_view> name)
    {
        Backend& model = backend();
        const auto constraint_dead = [&model](const Entry<ConstraintId> entry)
        {
            return !model.rows().is_live(entry.id);
        };
        DCHECK(!first_where(entries, constraint_dead).has_value())
            << "called `Model::add_variable` with " << entries[first_where(entries, constraint_dead).value_or(0)].id
            << " in its column, "
            << model.rows().why_not_live(entries[first_where(entries, constraint_dead).value_or(0)].id);
        DCHECK(variable_room().free >= 1) << "called `Model::add_variable` with the count of variables at "
                                          << variable_room().given << ", the most there may be";
        DCHECK(entries.size() <= nonzero_room().free)
            << "called `Model::add_variable` with a column of " << entries.size()
            << " entries, which take the count of nonzeros from " << nonzero_room().given << " past "
            << nonzero_room().last();
        DCHECK(is_finite(spec.objective))
            << "called `Model::add_variable` with the objective coefficient " << spec.objective;
        DCHECK(model.takes_lower_bound(spec.bounds.lower()))
            << "called `Model::add_variable` with the lower bound " << spec.bounds.lower()
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(model.takes_upper_bound(spec.bounds.upper()))
            << "called `Model::add_variable` with the upper bound " << spec.bounds.upper()
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        const auto value_refused = [](const Entry<ConstraintId> entry)
        {
            return !is_finite(entry.value);
        };
        DCHECK(!first_where(entries, value_refused).has_value())
            << "called `Model::add_variable` with the value "
            << entries[first_where(entries, value_refused).value_or(0)].value << " for "
            << entries[first_where(entries, value_refused).value_or(0)].id << " in its column";
        const auto value_too_large = [&model](const Entry<ConstraintId> entry)
        {
            return at_least(entry.value, model.large_matrix_value());
        };
        DCHECK(!first_where(entries, value_too_large).has_value())
            << "called `Model::add_variable` with the value "
            << entries[first_where(entries, value_too_large).value_or(0)].value << " for "
            << entries[first_where(entries, value_too_large).value_or(0)].id
            << " in its column, not below the large matrix value " << model.large_matrix_value() << " of the model";
        DCHECK(!first_constraint_twice(entries).has_value())
            << "called `Model::add_variable` with a column that holds "
            << first_constraint_twice(entries).value_or(ConstraintId{}) << " twice";

        const Variable variable(model.add_column(spec, entries));
        if (name.has_value() && !name->empty())
        {
            pass_name(variable.id(), *name);
        }
        return variable;
    }

    void Model::set_coefficient(const ConstraintId constraint, const Variable variable, const double value)
    {
        Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::set_coefficient` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(model.columns().is_live(variable.id())) << "called `Model::set_coefficient` with " << variable << ", "
                                                       << model.columns().why_not_live(variable.id());
        DCHECK(is_finite(value)) << "called `Model::set_coefficient` with the value " << value << " for " << variable
                                 << " in " << constraint;
        DCHECK(!at_least(value, model.large_matrix_value()))
            << "called `Model::set_coefficient` with the value " << value << " for " << variable << " in " << constraint
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";

        const Row row = model.rows().position_of(constraint);
        const Column column = model.columns().position_of(variable.id());
        check_edit_accepted(
            model.highs().changeCoeff(as_highs_index(row.value()), as_highs_index(column.value()), value));
    }

    void Model::scale_row(const ConstraintId constraint, const double factor)
    {
        Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::scale_row` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(is_finite(factor) && factor != 0.0)
            << "called `Model::scale_row` with the factor " << factor << " for " << constraint;

        const Row row = model.rows().position_of(constraint);
        DCHECK(keeps_lower(row_bounds_scaled(bounds(constraint), factor), model.infinite_bound()))
            << "called `Model::scale_row` with the factor " << factor << " for " << constraint
            << ", which takes its lower bound to " << row_bounds_scaled(bounds(constraint), factor).lower
            << ", not below the infinite bound " << model.infinite_bound() << " of the model in size";
        DCHECK(keeps_upper(row_bounds_scaled(bounds(constraint), factor), model.infinite_bound()))
            << "called `Model::scale_row` with the factor " << factor << " for " << constraint
            << ", which takes its upper bound to " << row_bounds_scaled(bounds(constraint), factor).upper
            << ", not below the infinite bound " << model.infinite_bound() << " of the model in size";
        DCHECK(!at_least(model.largest_in_row(row) * factor, model.large_matrix_value()))
            << "called `Model::scale_row` with the factor " << factor << " for " << constraint
            << ", which takes a coefficient to " << model.largest_in_row(row) * std::abs(factor)
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";

        check_edit_accepted(model.highs().scaleRow(as_highs_index(row.value()), factor));
    }

    void Model::scale_column(const Variable variable, const double factor)
    {
        Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::scale_column` with " << variable << ", " << model.columns().why_not_live(variable.id());
        DCHECK(is_finite(factor) && factor != 0.0)
            << "called `Model::scale_column` with the factor " << factor << " for " << variable;

        const Column column = model.columns().position_of(variable.id());
        DCHECK(type(variable) == VariableType::kContinuous)
            << "called `Model::scale_column` with " << variable << ", which is integer";
        DCHECK(keeps_lower(column_bounds_scaled(bounds(variable), factor), model.infinite_bound()))
            << "called `Model::scale_column` with the factor " << factor << " for " << variable
            << ", which takes its lower bound to " << column_bounds_scaled(bounds(variable), factor).lower
            << ", not below the infinite bound " << model.infinite_bound() << " of the model in size";
        DCHECK(keeps_upper(column_bounds_scaled(bounds(variable), factor), model.infinite_bound()))
            << "called `Model::scale_column` with the factor " << factor << " for " << variable
            << ", which takes its upper bound to " << column_bounds_scaled(bounds(variable), factor).upper
            << ", not below the infinite bound " << model.infinite_bound() << " of the model in size";
        DCHECK(!at_least(objective_coefficient(variable) * factor, model.infinite_cost()))
            << "called `Model::scale_column` with the factor " << factor << " for " << variable
            << ", which takes its objective coefficient to " << objective_coefficient(variable) * factor
            << ", not below the infinite cost " << model.infinite_cost() << " of the model in size";
        DCHECK(!at_least(model.largest_in_column(column) * factor, model.large_matrix_value()))
            << "called `Model::scale_column` with the factor " << factor << " for " << variable
            << ", which takes a coefficient to " << model.largest_in_column(column) * std::abs(factor)
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";

        check_edit_accepted(model.highs().scaleCol(as_highs_index(column.value()), factor));
    }

    void Model::replace_row_terms(const ConstraintId constraint, const RowBuffer& row)
    {
        Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::replace_row` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(!first_dead_variable(model.columns(), row.terms()).has_value())
            << "called `Model::replace_row` with an expression of "
            << first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}) << ", "
            << model.columns().why_not_live(first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}));
        const double constant = row.constant();
        DCHECK(is_finite(constant)) << "called `Model::replace_row` with an expression whose constant is " << constant;

        const Row position = model.rows().position_of(constraint);
        const Bounds held = bounds(constraint);
        [[maybe_unused]] const MovedBounds moved = moved_bounds(held, constant);
        DCHECK(model.takes_lower_bound(moved.lower))
            << "called `Model::replace_row` with the lower bound " << moved.lower
            << " once the constant is moved into it, not below the infinite bound " << model.infinite_bound()
            << " of the model";
        DCHECK(model.takes_upper_bound(moved.upper))
            << "called `Model::replace_row` with the upper bound " << moved.upper
            << " once the constant is moved into it, not above the negative of the infinite bound "
            << model.infinite_bound() << " of the model";

        const AssembledRow merged = model.assemble(row.terms());
        DCHECK(has_finite_values(merged))
            << "called `Model::replace_row` with an expression whose merged coefficient of "
            << first_non_finite_entry(model, merged);
        DCHECK(has_values_below(merged, model.large_matrix_value()))
            << "called `Model::replace_row` with an expression whose merged coefficient of "
            << first_entry_at_least(model, merged, model.large_matrix_value()) << ", not below the large matrix value "
            << model.large_matrix_value() << " of the model";
        DCHECK(merged.values.size() <= nonzero_room().free)
            << "called `Model::replace_row` with a row of " << merged.values.size()
            << " entries, which may take the count of nonzeros from " << nonzero_room().given << " past "
            << nonzero_room().last();

        // The bounds first: they are what HiGHS would refuse soonest, and changing them first leaves what a
        // replacement that succeeds leaves, since the bounds and the entries are changed apart.
        if (constant != 0.0)
        {
            const Bounds shifted = held.shifted(-constant);
            check_edit_accepted(
                model.highs().changeRowBounds(as_highs_index(position.value()), shifted.lower(), shifted.upper()));
        }
        model.replace_assembled_row(position);
    }

    Model Model::from_rows(const CompressedRows& rows, const std::span<const Bounds> row_bounds,
                           const std::span<const VariableSpec> variables, const ObjectiveSense sense,
                           const double offset)
    {
        return from_rows(rows, row_bounds, variables, sense, offset, Model());
    }

    Model Model::from_rows(const CompressedRows& rows, const std::span<const Bounds> row_bounds,
                           const std::span<const VariableSpec> variables, const ObjectiveSense sense,
                           const double offset, Model&& into)
    {
        Backend& model = into.backend();
        DCHECK(model.columns().given_count() == 0 && model.rows().given_count() == 0)
            << "called `Model::from_rows` with a model that has given " << model.columns().given_count()
            << " variables and " << model.rows().given_count() << " constraints";
        DCHECK(row_bounds.size() == rows.vector_count()) << "called `Model::from_rows` with " << rows.vector_count()
                                                         << " rows and " << row_bounds.size() << " bounds";
        DCHECK(counts_fit(rows.vector_count(), variables.size(), rows.entry_count()))
            << "called `Model::from_rows` with " << rows.vector_count() << " rows, " << variables.size()
            << " variables and " << rows.entry_count() << " entries, not each below " << kCountLimit;
        DCHECK(!first_index_past(rows.indices(), variables.size()).has_value())
            << "called `Model::from_rows` with "
            << rows.indices()[first_index_past(rows.indices(), variables.size()).value_or(0)] << " at entry "
            << first_index_past(rows.indices(), variables.size()).value_or(0) << ", past the " << variables.size()
            << " variables";
        DCHECK(!first_value_at_least(rows.values(), model.large_matrix_value()).has_value())
            << "called `Model::from_rows` with the value "
            << rows.values()[first_value_at_least(rows.values(), model.large_matrix_value()).value_or(0)]
            << " at entry " << first_value_at_least(rows.values(), model.large_matrix_value()).value_or(0)
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";
        DCHECK(!first_lower_refused(row_bounds, model.infinite_bound()).has_value())
            << "called `Model::from_rows` with the lower bound "
            << row_bounds[first_lower_refused(row_bounds, model.infinite_bound()).value_or(0)].lower()
            << " for the row at place " << first_lower_refused(row_bounds, model.infinite_bound()).value_or(0)
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_upper_refused(row_bounds, model.infinite_bound()).has_value())
            << "called `Model::from_rows` with the upper bound "
            << row_bounds[first_upper_refused(row_bounds, model.infinite_bound()).value_or(0)].upper()
            << " for the row at place " << first_upper_refused(row_bounds, model.infinite_bound()).value_or(0)
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_spec_lower_refused(variables, model.infinite_bound()).has_value())
            << "called `Model::from_rows` with the lower bound "
            << variables[first_spec_lower_refused(variables, model.infinite_bound()).value_or(0)].bounds.lower()
            << " for the variable at place " << first_spec_lower_refused(variables, model.infinite_bound()).value_or(0)
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_spec_upper_refused(variables, model.infinite_bound()).has_value())
            << "called `Model::from_rows` with the upper bound "
            << variables[first_spec_upper_refused(variables, model.infinite_bound()).value_or(0)].bounds.upper()
            << " for the variable at place " << first_spec_upper_refused(variables, model.infinite_bound()).value_or(0)
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_cost_refused(variables).has_value())
            << "called `Model::from_rows` with the objective coefficient "
            << variables[first_cost_refused(variables).value_or(0)].objective << " for the variable at place "
            << first_cost_refused(variables).value_or(0);
        DCHECK(is_finite(offset)) << "called `Model::from_rows` with the offset " << offset;

        model.pass_rows(rows, row_bounds, variables, sense, offset);
        return std::move(into);
    }

    Model Model::from_columns(const CompressedColumns& columns, const std::span<const VariableSpec> variables,
                              const std::span<const Bounds> row_bounds, const ObjectiveSense sense, const double offset)
    {
        return from_columns(columns, variables, row_bounds, sense, offset, Model());
    }

    Model Model::from_columns(const CompressedColumns& columns, const std::span<const VariableSpec> variables,
                              const std::span<const Bounds> row_bounds, const ObjectiveSense sense, const double offset,
                              Model&& into)
    {
        Backend& model = into.backend();
        DCHECK(model.columns().given_count() == 0 && model.rows().given_count() == 0)
            << "called `Model::from_columns` with a model that has given " << model.columns().given_count()
            << " variables and " << model.rows().given_count() << " constraints";
        DCHECK(variables.size() == columns.vector_count())
            << "called `Model::from_columns` with " << columns.vector_count() << " columns and " << variables.size()
            << " specs";
        DCHECK(counts_fit(columns.vector_count(), row_bounds.size(), columns.entry_count()))
            << "called `Model::from_columns` with " << columns.vector_count() << " columns, " << row_bounds.size()
            << " rows and " << columns.entry_count() << " entries, not each below " << kCountLimit;
        DCHECK(!first_index_past(columns.indices(), row_bounds.size()).has_value())
            << "called `Model::from_columns` with "
            << columns.indices()[first_index_past(columns.indices(), row_bounds.size()).value_or(0)] << " at entry "
            << first_index_past(columns.indices(), row_bounds.size()).value_or(0) << ", past the " << row_bounds.size()
            << " constraints";
        DCHECK(!first_value_at_least(columns.values(), model.large_matrix_value()).has_value())
            << "called `Model::from_columns` with the value "
            << columns.values()[first_value_at_least(columns.values(), model.large_matrix_value()).value_or(0)]
            << " at entry " << first_value_at_least(columns.values(), model.large_matrix_value()).value_or(0)
            << ", not below the large matrix value " << model.large_matrix_value() << " of the model";
        DCHECK(!first_lower_refused(row_bounds, model.infinite_bound()).has_value())
            << "called `Model::from_columns` with the lower bound "
            << row_bounds[first_lower_refused(row_bounds, model.infinite_bound()).value_or(0)].lower()
            << " for the row at place " << first_lower_refused(row_bounds, model.infinite_bound()).value_or(0)
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_upper_refused(row_bounds, model.infinite_bound()).has_value())
            << "called `Model::from_columns` with the upper bound "
            << row_bounds[first_upper_refused(row_bounds, model.infinite_bound()).value_or(0)].upper()
            << " for the row at place " << first_upper_refused(row_bounds, model.infinite_bound()).value_or(0)
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_spec_lower_refused(variables, model.infinite_bound()).has_value())
            << "called `Model::from_columns` with the lower bound "
            << variables[first_spec_lower_refused(variables, model.infinite_bound()).value_or(0)].bounds.lower()
            << " for the variable at place " << first_spec_lower_refused(variables, model.infinite_bound()).value_or(0)
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_spec_upper_refused(variables, model.infinite_bound()).has_value())
            << "called `Model::from_columns` with the upper bound "
            << variables[first_spec_upper_refused(variables, model.infinite_bound()).value_or(0)].bounds.upper()
            << " for the variable at place " << first_spec_upper_refused(variables, model.infinite_bound()).value_or(0)
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(!first_cost_refused(variables).has_value())
            << "called `Model::from_columns` with the objective coefficient "
            << variables[first_cost_refused(variables).value_or(0)].objective << " for the variable at place "
            << first_cost_refused(variables).value_or(0);
        DCHECK(is_finite(offset)) << "called `Model::from_columns` with the offset " << offset;

        model.pass_columns(columns, variables, row_bounds, sense, offset);
        return std::move(into);
    }
} // namespace hylix
