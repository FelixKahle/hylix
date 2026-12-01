// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The starts of a model's solves: an assignment made of the ids given, a full or a partial point handed to HiGHS as
// the start, the start dropped, and the basis HiGHS holds taken and set again, refused where its elements are not the
// model's as they stand; and a full point assessed as HiGHS assesses a start.

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsLpUtils.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/conversions.h"
#include "hylix/backend/highs_status.h"
#include "hylix/backend/model_checks.h"
#include "hylix/backend/position_table.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/id_table.h"
#include "hylix/solve/point_assessment.h"

namespace hylix
{
    namespace
    {
        // The side of a basis whose ids are of the index space `Space`.
        template<typename Space>
            requires(IndexSpace<Space>)
        constexpr BasisPart part_of()
        {
            return std::same_as<TypedIndex<Space, std::size_t, SentinelAtMax>, VariableId> ? BasisPart::kVariables
                                                                                           : BasisPart::kConstraints;
        }

        // Why the ids `held` of a basis are not the ids `live` of the model, as the text of a refusal: the counts of
        // both and the first id that differs. Both lists increase, as ids are given in increasing order and a removal
        // keeps the order of the rest. Cold: it builds the text of a refusal.
        template<typename Space>
            requires(IndexSpace<Space>)
        HYLIX_COLD HYLIX_NOINLINE std::string
        mismatch_of(const std::span<const TypedIndex<Space, std::size_t, SentinelAtMax>> held,
                    const std::span<const TypedIndex<Space, std::size_t, SentinelAtMax>> live)
        {
            const auto [held_end, live_end] = std::ranges::mismatch(held, live);
            // The first id that differs is the model's where the basis has none there or a later one, which it then
            // holds nowhere; the basis's otherwise, which the model then holds nowhere. One of the two is not at its
            // end, as the lists differ.
            const bool model_has_more = live_end != live.end() && (held_end == held.end() || *live_end < *held_end);
            const std::string detail = model_has_more ? absl::StrCat(*live_end, " has no status")
                                                      : absl::StrCat(*held_end, " is not the model's");
            if (held.size() == live.size())
            {
                return absl::StrCat("the basis holds ", held.size(), " ", Space::kName,
                                    "s, as the model does, but not the same ones: ", detail);
            }
            return absl::StrCat("the basis holds ", held.size(), " ", Space::kName, "s, where the model holds ",
                                live.size(), ": ", detail);
        }

        // A refusal of the side of a basis whose ids `held` are not the model's `live`; absent where they are.
        // `O(ids)`.
        template<typename Space>
            requires(IndexSpace<Space>)
        std::optional<BasisBreach> breach_of(const std::span<const TypedIndex<Space, std::size_t, SentinelAtMax>> held,
                                             const std::span<const TypedIndex<Space, std::size_t, SentinelAtMax>> live)
        {
            if (std::ranges::equal(held, live))
            {
                return std::nullopt;
            }
            return BasisBreach{
                .part = part_of<Space>(),
                .text = mismatch_of(held, live),
            };
        }

        // The statuses of `statuses` as HiGHS's.
        std::vector<HighsBasisStatus> highs_statuses_of(const std::span<const BasisStatus> statuses)
        {
            std::vector<HighsBasisStatus> held;
            held.reserve(statuses.size());
            for (const BasisStatus status : statuses)
            {
                held.push_back(highs_basis_status(status));
            }
            return held;
        }

        // HiGHS's statuses `statuses` as the library's, one per live element of `table`.
        template<typename I, typename P>
            requires(Index<I> && Index<P>)
        std::vector<BasisStatus> statuses_of(const PositionTable<I, P>& table,
                                             const std::vector<HighsBasisStatus>& statuses)
        {
            DCHECK(statuses.size() == table.live_count()) << "highs should hold a status per live element of a valid "
                                                             "basis; it holds "
                                                          << statuses.size() << " for " << table.live_count();

            std::vector<BasisStatus> held;
            held.reserve(statuses.size());
            for (const HighsBasisStatus status : statuses)
            {
                held.push_back(basis_status_of(status));
            }
            return held;
        }

        // Whether `value` is no start's: not finite, which HiGHS takes as no value.
        bool is_refused_value(const double value)
        {
            return !is_finite(value);
        }

        // The first of the live variables `live` that `values`, by id, holds no value for; absent where it holds one
        // for each. `O(live)`.
        std::optional<std::size_t> first_uncovered(const std::span<const VariableId> live,
                                                   const std::span<const double> values)
        {
            return first_where(live, [&values](const VariableId variable)
            {
                return variable.value() >= values.size();
            });
        }

        // The first of the live variables `live` whose value in `values`, by id, is no start's; absent where none is.
        // `O(live)`.
        std::optional<std::size_t> first_refused(const std::span<const VariableId> live,
                                                 const std::span<const double> values)
        {
            return first_where(live, [&values](const VariableId variable)
            {
                return variable.value() < values.size() && is_refused_value(values[variable.value()]);
            });
        }

        // The value of each column, read from `values` at the id of the live variable there, `live` in the order of
        // the columns.
        std::vector<double> column_values(const std::span<const VariableId> live, const std::span<const double> values)
        {
            std::vector<double> by_column;
            by_column.reserve(live.size());
            for (const VariableId variable : live)
            {
                DCHECK(variable.value() < values.size()) << "a live " << variable << " should have one of the "
                                                         << values.size() << " values of the assignment";
                by_column.push_back(values[variable.value()]);
            }
            return by_column;
        }

        // The first element of `start` that `breaks` holds of; absent where none does. `O(start)`.
        template<typename Predicate>
            requires(std::predicate<const Predicate&, const VariableValue&>)
        std::optional<VariableValue> first_element_where(const PartialAssignment& start, const Predicate breaks)
        {
            const auto found = std::ranges::find_if(start, breaks);
            if (found == start.end())
            {
                return std::nullopt;
            }
            return *found;
        }
    } // namespace

    Assignment Model::make_assignment(const double value) const
    {
        const Backend& model = backend();
        DCHECK(!std::isnan(value)) << "called `Model::make_assignment` with the value " << value;

        return Assignment(std::vector<double>(model.columns().given_count(), value));
    }

    void Model::set_start(const Assignment& start)
    {
        Backend& model = backend();
        const std::span<const VariableId> live = model.columns().ids();
        const std::span<const double> values = start.values();
        DCHECK(!first_uncovered(live, values).has_value())
            << "called `Model::set_start` with an assignment of " << values.size()
            << " variables, which holds no value for " << live[first_uncovered(live, values).value_or(0)];
        DCHECK(!first_refused(live, values).has_value())
            << "called `Model::set_start` with the value "
            << values[live[first_refused(live, values).value_or(0)].value()] << " for "
            << live[first_refused(live, values).value_or(0)];

        if (live.empty())
        {
            return;
        }
        HighsSolution point;
        point.col_value = column_values(live, values);
        check_edit_accepted(model.highs().setSolution(point));
    }

    void Model::set_start(const PartialAssignment& start)
    {
        Backend& model = backend();
        const auto dead = [&model](const VariableValue& element)
        {
            return !model.columns().is_live(element.variable.id());
        };
        DCHECK(!first_element_where(start, dead).has_value())
            << "called `Model::set_start` with " << first_element_where(start, dead).value_or(VariableValue{}).variable
            << ", "
            << model.columns().why_not_live(first_element_where(start, dead).value_or(VariableValue{}).variable.id());
        const auto refused = [](const VariableValue& element)
        {
            return is_refused_value(element.value);
        };
        DCHECK(!first_element_where(start, refused).has_value())
            << "called `Model::set_start` with the value "
            << first_element_where(start, refused).value_or(VariableValue{}).value << " for "
            << first_element_where(start, refused).value_or(VariableValue{}).variable;

        if (start.empty())
        {
            return;
        }
        std::vector<HighsInt> columns;
        std::vector<double> values;
        columns.reserve(start.size());
        values.reserve(start.size());
        for (const VariableValue& element : start)
        {
            columns.push_back(as_highs_index(model.columns().position_of(element.variable.id()).value()));
            values.push_back(element.value);
        }
        check_edit_accepted(model.highs().setSolution(as_highs_index(columns.size()), columns.data(), values.data()));
    }

    void Model::discard_start()
    {
        check_edit_accepted(backend().highs().clearSolver());
    }

    PointAssessment Model::assess(const Assignment& point)
    {
        Backend& model = backend();
        const std::span<const VariableId> live = model.columns().ids();
        const std::span<const double> values = point.values();
        DCHECK(!first_uncovered(live, values).has_value())
            << "called `Model::assess` with an assignment of " << values.size()
            << " variables, which holds no value for " << live[first_uncovered(live, values).value_or(0)];
        DCHECK(!first_refused(live, values).has_value())
            << "called `Model::assess` with the value " << values[live[first_refused(live, values).value_or(0)].value()]
            << " for " << live[first_refused(live, values).value_or(0)];

        Highs& highs = model.highs();
        // HiGHS's sum of the rows reads the matrix column-wise. It cannot fail: `Highs::ensureColwise` (`Highs.h`)
        // converts and answers `kOk` whatever it holds.
        highs.ensureColwise();
        HighsSolution handed;
        handed.col_value = column_values(live, values);
        handed.value_valid = true;
        check_read_answered(calculateRowValuesQuad(highs.getLp(), handed));
        bool valid = false;
        bool integral = false;
        bool feasible = false;
        [[maybe_unused]] const HighsStatus status =
            assessLpPrimalSolution("", highs.getOptions(), highs.getLp(), handed, valid, integral, feasible);
        // The row values handed are HiGHS's own sum at the point, so HiGHS finds them the point's.
        DCHECK(status != HighsStatus::kError && valid)
            << "highs should assess a point whose row values it summed; it answered " << highsStatusToString(status);

        if (feasible)
        {
            return PointAssessment::kFeasible;
        }
        return integral ? PointAssessment::kInfeasible : PointAssessment::kFractional;
    }

    std::optional<Basis> Model::current_basis() const
    {
        const Backend& model = backend();
        const HighsBasis& held = model.highs().getBasis();
        if (!held.valid)
        {
            return std::nullopt;
        }

        const std::span<const VariableId> variables = model.columns().ids();
        const std::span<const ConstraintId> constraints = model.rows().ids();
        return Basis(
            IdTable<VariableId, BasisStatus>(std::vector<VariableId>(variables.begin(), variables.end()),
                                             statuses_of(model.columns(), held.col_status)),
            IdTable<ConstraintId, BasisStatus>(std::vector<ConstraintId>(constraints.begin(), constraints.end()),
                                               statuses_of(model.rows(), held.row_status)));
    }

    std::expected<void, BasisBreach> Model::set_basis(const Basis& basis)
    {
        Backend& model = backend();

        if (std::optional<BasisBreach> breach = breach_of<VariableSpace>(basis.variables_.ids(), model.columns().ids()))
        {
            return std::unexpected(*std::move(breach));
        }
        if (std::optional<BasisBreach> breach =
                breach_of<ConstraintSpace>(basis.constraints_.ids(), model.rows().ids()))
        {
            return std::unexpected(*std::move(breach));
        }

        // Every basis is handed as an alien one, which HiGHS factors and repairs. For a model with no row it only
        // turns each basic status nonbasic, writing into its own basis, which every call that changes the count of
        // columns sizes to the columns (`forceHighsSolutionBasisSize`, from `returnFromHighs`).
        HighsBasis handed;
        handed.alien = true;
        handed.col_status = highs_statuses_of(basis.variables_.values());
        handed.row_status = highs_statuses_of(basis.constraints_.values());
        check_edit_accepted(model.highs().setBasis(handed));
        return {};
    }
} // namespace hylix
