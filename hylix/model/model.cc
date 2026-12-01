// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/conversions.h"
#include "hylix/backend/highs_status.h"
#include "hylix/backend/model_checks.h"
#include "hylix/constraint/bounds.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/model/live_handles.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/row_buffer.h"
#include "hylix/model/variable_spec.h"

namespace hylix
{
    namespace
    {
        // The lower bound HiGHS holds for the column at `column`.
        double column_lower_of(const Backend& model, const Column column)
        {
            const HighsLp& lp = model.highs().getLp();
            DCHECK(column.value() < lp.col_lower_.size())
                << "the column " << column << " of a live variable should lie within the " << lp.col_lower_.size()
                << " bounds highs holds";
            return lp.col_lower_[column.value()];
        }

        // The upper bound HiGHS holds for the column at `column`.
        double column_upper_of(const Backend& model, const Column column)
        {
            const HighsLp& lp = model.highs().getLp();
            DCHECK(column.value() < lp.col_upper_.size())
                << "the column " << column << " of a live variable should lie within the " << lp.col_upper_.size()
                << " bounds highs holds";
            return lp.col_upper_[column.value()];
        }

        // The lower bound HiGHS holds for the row at `row`.
        double row_lower_of(const Backend& model, const Row row)
        {
            const HighsLp& lp = model.highs().getLp();
            DCHECK(row.value() < lp.row_lower_.size())
                << "the row " << row << " of a live constraint should lie within the " << lp.row_lower_.size()
                << " bounds highs holds";
            return lp.row_lower_[row.value()];
        }

        // The upper bound HiGHS holds for the row at `row`.
        double row_upper_of(const Backend& model, const Row row)
        {
            const HighsLp& lp = model.highs().getLp();
            DCHECK(row.value() < lp.row_upper_.size())
                << "the row " << row << " of a live constraint should lie within the " << lp.row_upper_.size()
                << " bounds highs holds";
            return lp.row_upper_[row.value()];
        }

        // Whether two of `positions` are equal. `O(n log n)`; called only inside a check.
        bool has_duplicate(std::vector<HighsInt> positions)
        {
            std::ranges::sort(positions);
            return std::ranges::adjacent_find(positions) != positions.end();
        }

        // The first of `positions` held twice, for the message of a failed check; -1 where none is.
        HighsInt first_duplicate(std::vector<HighsInt> positions)
        {
            std::ranges::sort(positions);
            const auto found = std::ranges::adjacent_find(positions);
            return found == positions.end() ? -1 : *found;
        }

        // A count HiGHS reports, as a `std::size_t`.
        std::size_t as_count(const HighsInt count)
        {
            DCHECK(count >= 0) << "a count highs reports should not be negative; it is " << count;

            // Exact: not negative, by the check above.
            return static_cast<std::size_t>(count);
        }

        // The name HiGHS holds at `position` of `names`; absent where it holds none there.
        std::optional<std::string_view> name_in(const std::vector<std::string>& names, const std::size_t position)
        {
            if (position >= names.size() || names[position].empty())
            {
                return std::nullopt;
            }
            return std::string_view(names[position]);
        }

        // How many more ids may be given where `given` are: the given count stays below `kCountLimit`.
        std::size_t room_after(const std::size_t given)
        {
            DCHECK(given < kCountLimit) << "the count of ids given, " << given << ", should be below " << kCountLimit;

            return kCountLimit - 1 - given;
        }
    } // namespace

    Model::Model()
        : backend_(std::make_unique<Backend>())
    {
    }

    Model::Model(const std::string_view name)
        : Model()
    {
        if (!name.empty())
        {
            set_name(name);
        }
    }

    Model::Model(Model&& other) noexcept = default;

    Model& Model::operator=(Model&& other) noexcept = default;

    Model::~Model() = default;

    Backend& Model::backend()
    {
        DCHECK(backend_ != nullptr) << "called a member of a `Model` that was moved from";
        DCHECK(backend_->stage() == BackendStage::kIdle) << "called a member of a `Model` from one of its handlers";

        return *backend_;
    }

    const Backend& Model::backend() const
    {
        DCHECK(backend_ != nullptr) << "called a member of a `Model` that was moved from";
        DCHECK(backend_->stage() == BackendStage::kIdle) << "called a member of a `Model` from one of its handlers";

        return *backend_;
    }

    Model::IdRoom Model::variable_room() const
    {
        const std::size_t given = backend().columns().given_count();
        return IdRoom{
            .given = given,
            .free = room_after(given),
        };
    }

    std::string Model::why_not_live(const VariableId variable) const
    {
        return backend().columns().why_not_live(variable);
    }

    double Model::large_matrix_value() const
    {
        return backend().large_matrix_value();
    }

    double Model::infinite_bound() const
    {
        return backend().infinite_bound();
    }

    Model::IdRoom Model::constraint_room() const
    {
        const std::size_t given = backend().constraints_given();
        return IdRoom{
            .given = given,
            .free = room_after(given),
        };
    }

    Model::IdRoom Model::nonzero_room() const
    {
        const std::size_t given = backend().nonzeros_given();
        return IdRoom{
            .given = given,
            .free = room_after(given),
        };
    }

    Variable Model::add_variable(const VariableSpec& spec, const std::optional<std::string_view> name)
    {
        Backend& model = backend();
        DCHECK(variable_room().free >= 1) << "called `Model::add_variable` with the count of variables at "
                                          << variable_room().given << ", the most there may be";
        DCHECK(is_finite(spec.objective))
            << "called `Model::add_variable` with the objective coefficient " << spec.objective;
        DCHECK(model.takes_lower_bound(spec.bounds.lower()))
            << "called `Model::add_variable` with the lower bound " << spec.bounds.lower()
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(model.takes_upper_bound(spec.bounds.upper()))
            << "called `Model::add_variable` with the upper bound " << spec.bounds.upper()
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";

        const Variable variable(model.add_columns(1, spec).front());
        if (name.has_value() && !name->empty())
        {
            pass_name(variable.id(), *name);
        }
        return variable;
    }

    BinaryVariable Model::add_binary(const std::optional<std::string_view> name)
    {
        Backend& model = backend();
        DCHECK(variable_room().free >= 1) << "called `Model::add_binary` with the count of variables at "
                                          << variable_room().given << ", the most there may be";

        const BinaryVariable variable(model.add_columns(1, binary_spec()).front());
        if (name.has_value() && !name->empty())
        {
            pass_name(variable.id(), *name);
        }
        return variable;
    }

    IdBlock<VariableId> Model::add_variable_block(const std::size_t count, const VariableSpec& spec)
    {
        Backend& model = backend();
        DCHECK(count <= variable_room().free)
            << "called `Model::add_variable_block` with " << count << " variables, which take the count of variables "
            << "from " << variable_room().given << " past " << variable_room().last();
        DCHECK(is_finite(spec.objective))
            << "called `Model::add_variables` with the objective coefficient " << spec.objective;
        DCHECK(model.takes_lower_bound(spec.bounds.lower()))
            << "called `Model::add_variables` with the lower bound " << spec.bounds.lower()
            << ", not below the infinite bound " << model.infinite_bound() << " of the model";
        DCHECK(model.takes_upper_bound(spec.bounds.upper()))
            << "called `Model::add_variables` with the upper bound " << spec.bounds.upper()
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";

        return model.add_columns(count, spec);
    }

    IdBlock<VariableId> Model::add_variable_block(const std::span<const VariableSpec> specs)
    {
        Backend& model = backend();
        DCHECK(specs.size() <= variable_room().free) << "called `Model::add_variable_block` with " << specs.size()
                                                     << " variables, which take the count of variables from "
                                                     << variable_room().given << " past " << variable_room().last();
        for (std::size_t place = 0; place < specs.size(); ++place)
        {
            const VariableSpec& spec = specs[place];
            DCHECK(is_finite(spec.objective)) << "called `Model::add_variables` with the objective coefficient "
                                              << spec.objective << " for the variable at place " << place;
            DCHECK(model.takes_lower_bound(spec.bounds.lower()))
                << "called `Model::add_variables` with the lower bound " << spec.bounds.lower()
                << " for the variable at place " << place << ", not below the infinite bound " << model.infinite_bound()
                << " of the model";
            DCHECK(model.takes_upper_bound(spec.bounds.upper()))
                << "called `Model::add_variables` with the upper bound " << spec.bounds.upper()
                << " for the variable at place " << place << ", not above the negative of the infinite bound "
                << model.infinite_bound() << " of the model";
        }

        return model.add_columns(specs);
    }

    ConstraintId Model::add_row(const RowBuffer& row, const Bounds bounds, const std::optional<std::string_view> name)
    {
        Backend& model = backend();
        DCHECK(!first_dead_variable(model.columns(), row.terms()).has_value())
            << "called `Model::add_constraint` with an expression of "
            << first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}) << ", "
            << model.columns().why_not_live(first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}));
        DCHECK(constraint_room().free >= 1) << "called `Model::add_constraint` with the count of constraints at "
                                            << constraint_room().given << ", the most there may be";
        const double constant = row.constant();
        DCHECK(is_finite(constant)) << "called `Model::add_constraint` with an expression whose constant is "
                                    << constant;
        [[maybe_unused]] const MovedBounds moved = moved_bounds(bounds, constant);
        DCHECK(model.takes_lower_bound(moved.lower))
            << "called `Model::add_constraint` with the lower bound " << moved.lower
            << " once the constant is moved into it, not below the infinite bound " << model.infinite_bound()
            << " of the model";
        DCHECK(model.takes_upper_bound(moved.upper))
            << "called `Model::add_constraint` with the upper bound " << moved.upper
            << " once the constant is moved into it, not above the negative of the infinite bound "
            << model.infinite_bound() << " of the model";

        const AssembledRow merged = model.assemble(row.terms());
        DCHECK(has_finite_values(merged)) << "called `Model::add_constraint` with a row whose merged coefficient of "
                                          << first_non_finite_entry(model, merged);
        DCHECK(has_values_below(merged, model.large_matrix_value()))
            << "called `Model::add_constraint` with a row whose merged coefficient of "
            << first_entry_at_least(model, merged, model.large_matrix_value()) << ", not below the large matrix value "
            << model.large_matrix_value() << " of the model";
        DCHECK(merged.values.size() <= room_after(model.nonzeros_given()))
            << "called `Model::add_constraint` with a row of " << merged.values.size()
            << " entries, which take the count of nonzeros from " << model.nonzeros_given() << " past "
            << kCountLimit - 1;

        const ConstraintId constraint = model.add_assembled_row(bounds.shifted(-constant));
        if (name.has_value() && !name->empty())
        {
            pass_name(constraint, *name);
        }
        return constraint;
    }

    void Model::open_batch()
    {
        backend().open_batch();
    }

    void Model::gather_row(const RowBuffer& row, const Bounds bounds)
    {
        Backend& model = backend();
        [[maybe_unused]] const std::size_t place = model.batch_row_count();
        DCHECK(constraint_room().free >= 1) << "called `Model::add_constraints` with a row at place " << place
                                            << " that takes the count of constraints past " << constraint_room().last();
        DCHECK(!first_dead_variable(model.columns(), row.terms()).has_value())
            << "called `Model::add_constraints` with a row at place " << place << " of "
            << first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}) << ", "
            << model.columns().why_not_live(first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}));
        const double constant = row.constant();
        DCHECK(is_finite(constant)) << "called `Model::add_constraints` with a row at place " << place
                                    << " whose constant is " << constant;
        [[maybe_unused]] const MovedBounds moved = moved_bounds(bounds, constant);
        DCHECK(model.takes_lower_bound(moved.lower))
            << "called `Model::add_constraints` with a row at place " << place << " whose lower bound is "
            << moved.lower << " once the constant is moved into it, not below the infinite bound "
            << model.infinite_bound() << " of the model";
        DCHECK(model.takes_upper_bound(moved.upper))
            << "called `Model::add_constraints` with a row at place " << place << " whose upper bound is "
            << moved.upper << " once the constant is moved into it, not above the negative of the infinite bound "
            << model.infinite_bound() << " of the model";

        const AssembledRow merged = model.assemble(row.terms());
        DCHECK(has_finite_values(merged)) << "called `Model::add_constraints` with a row at place " << place
                                          << " whose merged coefficient of " << first_non_finite_entry(model, merged);
        DCHECK(has_values_below(merged, model.large_matrix_value()))
            << "called `Model::add_constraints` with a row at place " << place << " whose merged coefficient of "
            << first_entry_at_least(model, merged, model.large_matrix_value()) << ", not below the large matrix value "
            << model.large_matrix_value() << " of the model";
        DCHECK(merged.values.size() <= room_after(model.nonzeros_given()))
            << "called `Model::add_constraints` with a row at place " << place << " of " << merged.values.size()
            << " entries, which take the count of nonzeros from " << model.nonzeros_given() << " past "
            << kCountLimit - 1;

        model.gather_assembled_row(bounds.shifted(-constant));
    }

    IdBlock<ConstraintId> Model::close_batch()
    {
        return backend().close_batch();
    }

    void Model::replace_objective(const RowBuffer& row, const ObjectiveSense sense)
    {
        Backend& model = backend();
        DCHECK(!first_dead_variable(model.columns(), row.terms()).has_value())
            << "called `Model::set_objective` with an expression of "
            << first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}) << ", "
            << model.columns().why_not_live(first_dead_variable(model.columns(), row.terms()).value_or(VariableId{}));
        const double constant = row.constant();
        DCHECK(is_finite(constant)) << "called `Model::set_objective` with an expression whose constant is "
                                    << constant;

        const AssembledRow merged = model.assemble(row.terms());
        DCHECK(has_finite_values(merged))
            << "called `Model::set_objective` with an expression whose merged coefficient of "
            << first_non_finite_entry(model, merged);

        model.replace_costs_with_assembled();
        check_edit_accepted(model.highs().changeObjectiveOffset(constant));
        check_edit_accepted(model.highs().changeObjectiveSense(highs_objective_sense(sense)));
    }

    void Model::set_objective_coefficient(const Variable variable, const double coefficient)
    {
        Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id())) << "called `Model::set_objective_coefficient` with " << variable
                                                       << ", " << model.columns().why_not_live(variable.id());
        DCHECK(is_finite(coefficient)) << "called `Model::set_objective_coefficient` with the coefficient "
                                       << coefficient << " for " << variable;

        const Column column = model.columns().position_of(variable.id());
        check_edit_accepted(model.highs().changeColCost(as_highs_index(column.value()), coefficient));
    }

    void Model::set_objective_offset(const double offset)
    {
        Backend& model = backend();
        DCHECK(is_finite(offset)) << "called `Model::set_objective_offset` with the offset " << offset;

        check_edit_accepted(model.highs().changeObjectiveOffset(offset));
    }

    void Model::set_objective_sense(const ObjectiveSense sense)
    {
        check_edit_accepted(backend().highs().changeObjectiveSense(highs_objective_sense(sense)));
    }

    void Model::set_bounds(const Variable variable, const Bounds bounds)
    {
        Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::set_bounds` with " << variable << ", " << model.columns().why_not_live(variable.id());
        DCHECK(model.takes_lower_bound(bounds.lower()))
            << "called `Model::set_bounds` with the lower bound " << bounds.lower() << ", not below the infinite bound "
            << model.infinite_bound() << " of the model";
        DCHECK(model.takes_upper_bound(bounds.upper()))
            << "called `Model::set_bounds` with the upper bound " << bounds.upper()
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";

        const Column column = model.columns().position_of(variable.id());
        check_edit_accepted(
            model.highs().changeColBounds(as_highs_index(column.value()), bounds.lower(), bounds.upper()));
    }

    void Model::set_lower(const Variable variable, const double lower)
    {
        Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::set_lower` with " << variable << ", " << model.columns().why_not_live(variable.id());
        DCHECK(model.takes_lower_bound(lower))
            << "called `Model::set_lower` with the lower bound " << lower << ", not below the infinite bound "
            << model.infinite_bound() << " of the model";

        const Column column = model.columns().position_of(variable.id());
        const double upper = column_upper_of(model, column);
        check_edit_accepted(model.highs().changeColBounds(as_highs_index(column.value()), lower, upper));
    }

    void Model::set_upper(const Variable variable, const double upper)
    {
        Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::set_upper` with " << variable << ", " << model.columns().why_not_live(variable.id());
        DCHECK(model.takes_upper_bound(upper))
            << "called `Model::set_upper` with the upper bound " << upper
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";

        const Column column = model.columns().position_of(variable.id());
        const double lower = column_lower_of(model, column);
        check_edit_accepted(model.highs().changeColBounds(as_highs_index(column.value()), lower, upper));
    }

    void Model::set_type(const Variable variable, const VariableType type)
    {
        Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::set_type` with " << variable << ", " << model.columns().why_not_live(variable.id());

        const Column column = model.columns().position_of(variable.id());
        check_edit_accepted(
            model.highs().changeColIntegrality(as_highs_index(column.value()), highs_variable_type(type)));
    }

    void Model::set_bounds(const ConstraintId constraint, const Bounds bounds)
    {
        Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::set_bounds` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(model.takes_lower_bound(bounds.lower()))
            << "called `Model::set_bounds` with the lower bound " << bounds.lower() << ", not below the infinite bound "
            << model.infinite_bound() << " of the model";
        DCHECK(model.takes_upper_bound(bounds.upper()))
            << "called `Model::set_bounds` with the upper bound " << bounds.upper()
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";

        const Row row = model.rows().position_of(constraint);
        check_edit_accepted(model.highs().changeRowBounds(as_highs_index(row.value()), bounds.lower(), bounds.upper()));
    }

    void Model::set_lower(const ConstraintId constraint, const double lower)
    {
        Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::set_lower` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(model.takes_lower_bound(lower))
            << "called `Model::set_lower` with the lower bound " << lower << ", not below the infinite bound "
            << model.infinite_bound() << " of the model";

        const Row row = model.rows().position_of(constraint);
        const double upper = row_upper_of(model, row);
        check_edit_accepted(model.highs().changeRowBounds(as_highs_index(row.value()), lower, upper));
    }

    void Model::set_upper(const ConstraintId constraint, const double upper)
    {
        Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::set_upper` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(model.takes_upper_bound(upper))
            << "called `Model::set_upper` with the upper bound " << upper
            << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";

        const Row row = model.rows().position_of(constraint);
        const double lower = row_lower_of(model, row);
        check_edit_accepted(model.highs().changeRowBounds(as_highs_index(row.value()), lower, upper));
    }

    void Model::set_bounds_of(const std::span<const BoundsChange<VariableId>> changes)
    {
        Backend& model = backend();
        std::vector<HighsInt> columns;
        std::vector<double> lower;
        std::vector<double> upper;
        columns.reserve(changes.size());
        lower.reserve(changes.size());
        upper.reserve(changes.size());
        for (const BoundsChange<VariableId>& change : changes)
        {
            DCHECK(model.columns().is_live(change.id))
                << "called `Model::set_bounds` with " << change.id << ", " << model.columns().why_not_live(change.id);
            DCHECK(model.takes_lower_bound(change.bounds.lower()))
                << "called `Model::set_bounds` with the lower bound " << change.bounds.lower() << " for " << change.id
                << ", not below the infinite bound " << model.infinite_bound() << " of the model";
            DCHECK(model.takes_upper_bound(change.bounds.upper()))
                << "called `Model::set_bounds` with the upper bound " << change.bounds.upper() << " for " << change.id
                << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
            columns.push_back(as_highs_index(model.columns().position_of(change.id).value()));
            lower.push_back(change.bounds.lower());
            upper.push_back(change.bounds.upper());
        }
        DCHECK(!has_duplicate(columns)) << "called `Model::set_bounds` with "
                                        << model.columns().id_at(Column{as_count(first_duplicate(columns))})
                                        << " named twice";

        if (columns.empty())
        {
            return;
        }
        check_edit_accepted(
            model.highs().changeColsBounds(as_highs_index(columns.size()), columns.data(), lower.data(), upper.data()));
    }

    void Model::set_bounds_of(const std::span<const BoundsChange<ConstraintId>> changes)
    {
        Backend& model = backend();
        std::vector<HighsInt> rows;
        std::vector<double> lower;
        std::vector<double> upper;
        rows.reserve(changes.size());
        lower.reserve(changes.size());
        upper.reserve(changes.size());
        for (const BoundsChange<ConstraintId>& change : changes)
        {
            DCHECK(model.rows().is_live(change.id))
                << "called `Model::set_bounds` with " << change.id << ", " << model.rows().why_not_live(change.id);
            DCHECK(model.takes_lower_bound(change.bounds.lower()))
                << "called `Model::set_bounds` with the lower bound " << change.bounds.lower() << " for " << change.id
                << ", not below the infinite bound " << model.infinite_bound() << " of the model";
            DCHECK(model.takes_upper_bound(change.bounds.upper()))
                << "called `Model::set_bounds` with the upper bound " << change.bounds.upper() << " for " << change.id
                << ", not above the negative of the infinite bound " << model.infinite_bound() << " of the model";
            rows.push_back(as_highs_index(model.rows().position_of(change.id).value()));
            lower.push_back(change.bounds.lower());
            upper.push_back(change.bounds.upper());
        }
        DCHECK(!has_duplicate(rows)) << "called `Model::set_bounds` with "
                                     << model.rows().id_at(Row{as_count(first_duplicate(rows))}) << " named twice";

        if (rows.empty())
        {
            return;
        }
        check_edit_accepted(
            model.highs().changeRowsBounds(as_highs_index(rows.size()), rows.data(), lower.data(), upper.data()));
    }

    std::size_t Model::variable_count() const
    {
        return backend().columns().live_count();
    }

    std::size_t Model::constraint_count() const
    {
        return backend().rows().live_count();
    }

    std::size_t Model::nonzero_count() const
    {
        return as_count(backend().highs().getNumNz());
    }

    Bounds Model::bounds(const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::bounds` with " << variable << ", " << model.columns().why_not_live(variable.id());

        const std::size_t column = model.columns().position_of(variable.id()).value();
        const HighsLp& lp = model.highs().getLp();
        DCHECK(column < lp.col_lower_.size() && column < lp.col_upper_.size())
            << "the column " << column << " of a live variable should lie within the " << lp.col_lower_.size()
            << " bounds highs holds";
        return Bounds::between(lp.col_lower_[column], lp.col_upper_[column]);
    }

    VariableType Model::type(const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::type` with " << variable << ", " << model.columns().why_not_live(variable.id());

        const std::size_t column = model.columns().position_of(variable.id()).value();
        const HighsLp& lp = model.highs().getLp();
        if (lp.integrality_.empty())
        {
            return VariableType::kContinuous;
        }
        DCHECK(column < lp.integrality_.size())
            << "the column " << column << " of a live variable should lie within the " << lp.integrality_.size()
            << " kinds highs holds";
        return variable_type_of(lp.integrality_[column]);
    }

    double Model::objective_coefficient(const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id())) << "called `Model::objective_coefficient` with " << variable
                                                       << ", " << model.columns().why_not_live(variable.id());

        const std::size_t column = model.columns().position_of(variable.id()).value();
        const HighsLp& lp = model.highs().getLp();
        DCHECK(column < lp.col_cost_.size()) << "the column " << column << " of a live variable should lie within the "
                                             << lp.col_cost_.size() << " costs highs holds";
        return lp.col_cost_[column];
    }

    Bounds Model::bounds(const ConstraintId constraint) const
    {
        const Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::bounds` with " << constraint << ", " << model.rows().why_not_live(constraint);

        const std::size_t row = model.rows().position_of(constraint).value();
        const HighsLp& lp = model.highs().getLp();
        DCHECK(row < lp.row_lower_.size() && row < lp.row_upper_.size())
            << "the row " << row << " of a live constraint should lie within the " << lp.row_lower_.size()
            << " bounds highs holds";
        return Bounds::between(lp.row_lower_[row], lp.row_upper_[row]);
    }

    ObjectiveSense Model::objective_sense() const
    {
        return objective_sense_of(backend().highs().getLp().sense_);
    }

    double Model::objective_offset() const
    {
        return backend().highs().getLp().offset_;
    }

    bool Model::is_live(const Variable variable) const
    {
        return is_live(variable.id());
    }

    bool Model::is_live(const VariableId variable) const
    {
        return backend().columns().is_live(variable);
    }

    bool Model::is_live(const ConstraintId constraint) const
    {
        return backend().rows().is_live(constraint);
    }

    LiveVariables Model::variables() const
    {
        return LiveVariables(backend().columns().ids());
    }

    LiveConstraints Model::constraints() const
    {
        return LiveConstraints(backend().rows().ids());
    }

    std::optional<BinaryVariable> Model::as_binary(const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::as_binary` with " << variable << ", " << model.columns().why_not_live(variable.id());

        const Bounds held = bounds(variable);
        if (type(variable) != VariableType::kInteger || held.lower() < 0.0 || held.upper() > 1.0)
        {
            return std::nullopt;
        }
        return BinaryVariable(variable.id());
    }

    std::optional<std::string_view> Model::name() const
    {
        const std::string& held = backend().highs().getLp().model_name_;
        if (held.empty())
        {
            return std::nullopt;
        }
        return std::string_view(held);
    }

    std::optional<std::string_view> Model::name(const Variable variable) const
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::name` with " << variable << ", " << model.columns().why_not_live(variable.id());

        const Column column = model.columns().position_of(variable.id());
        return name_in(model.highs().getLp().col_names_, column.value());
    }

    std::optional<std::string_view> Model::name(const ConstraintId constraint) const
    {
        const Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::name` with " << constraint << ", " << model.rows().why_not_live(constraint);

        const Row row = model.rows().position_of(constraint);
        return name_in(model.highs().getLp().row_names_, row.value());
    }

    void Model::set_name(const std::optional<std::string_view> name)
    {
        check_edit_accepted(backend().highs().passModelName(std::string(name.value_or(std::string_view()))));
    }

    void Model::set_name(const Variable variable, const std::string_view name)
    {
        const Backend& model = backend();
        DCHECK(model.columns().is_live(variable.id()))
            << "called `Model::set_name` with " << variable << ", " << model.columns().why_not_live(variable.id());
        DCHECK(!name.empty()) << "called `Model::set_name` with an empty name for " << variable;

        pass_name(variable.id(), name);
    }

    void Model::set_name(const ConstraintId constraint, const std::string_view name)
    {
        const Backend& model = backend();
        DCHECK(model.rows().is_live(constraint))
            << "called `Model::set_name` with " << constraint << ", " << model.rows().why_not_live(constraint);
        DCHECK(!name.empty()) << "called `Model::set_name` with an empty name for " << constraint;

        pass_name(constraint, name);
    }

    void Model::pass_name(const VariableId variable, const std::string_view name)
    {
        Backend& model = backend();
        DCHECK(!name.empty()) << "called `Model::pass_name` with an empty name for " << variable;

        const Column column = model.columns().position_of(variable);
        check_edit_accepted(model.highs().passColName(as_highs_index(column.value()), std::string(name)));
    }

    void Model::pass_name(const ConstraintId constraint, const std::string_view name)
    {
        Backend& model = backend();
        DCHECK(!name.empty()) << "called `Model::pass_name` with an empty name for " << constraint;

        const Row row = model.rows().position_of(constraint);
        check_edit_accepted(model.highs().passRowName(as_highs_index(row.value()), std::string(name)));
    }

    std::optional<Variable> Model::find_variable(const std::string_view name) const
    {
        const Backend& model = backend();

        // HiGHS knows an unnamed column by the empty name, and would find the one unnamed column by it.
        if (name.empty())
        {
            return std::nullopt;
        }
        const std::optional<Column> column = model.find_column(name);
        if (!column.has_value())
        {
            return std::nullopt;
        }
        return Variable(model.columns().id_at(*column));
    }

    std::optional<ConstraintId> Model::find_constraint(const std::string_view name) const
    {
        const Backend& model = backend();

        // HiGHS knows an unnamed row by the empty name, and would find the one unnamed row by it.
        if (name.empty())
        {
            return std::nullopt;
        }
        const std::optional<Row> row = model.find_row(name);
        if (!row.has_value())
        {
            return std::nullopt;
        }
        return model.rows().id_at(*row);
    }
} // namespace hylix
