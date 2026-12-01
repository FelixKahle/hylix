// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What a run leaves besides its point: the dual and the primal ray of a model with no optimum, as the last run
// recorded it, the ranging of an optimal basis, and an irreducible infeasible subsystem; each asked of HiGHS and
// copied by id, with HiGHS's sentinels turned into absent values, and refused before HiGHS is called where HiGHS's own
// code cannot take it.

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsIis.h"
#include "highs/lp_data/HighsInfo.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsRanging.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/conversions.h"
#include "hylix/backend/highs_status.h"
#include "hylix/backend/position_table.h"
#include "hylix/backend/thread_scheduler.h"
#include "hylix/backend/thread_stage.h"
#include "hylix/collection/handle.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/model/model.h"
#include "hylix/solve/element_handle.h"
#include "hylix/solve/id_table.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"

namespace hylix
{
    namespace
    {
        // The ids of the live elements of the kind of `H`, in the order HiGHS holds them, which is the order of their
        // ids.
        template<typename H>
            requires(ElementHandle<H>)
        std::span<const IdOf<H>> live_ids(const Backend& model)
        {
            if constexpr (std::same_as<H, Variable>)
            {
                return model.columns().ids();
            }
            else
            {
                return model.rows().ids();
            }
        }

        // What HiGHS answers when asked for its ray of the kind of `H`, a dual one for a constraint and a primal one
        // for a variable, with `values` to write it into, or null to ask only whether it records one.
        template<typename H>
            requires(ElementHandle<H>)
        HighsStatus ask_ray(Highs& highs, bool& has_ray, double* const values)
        {
            if constexpr (std::same_as<H, ConstraintId>)
            {
                return highs.getDualRay(has_ray, values);
            }
            else
            {
                return highs.getPrimalRay(has_ray, values);
            }
        }

        // The ray of the kind of `H` the last run left, by id; absent where HiGHS records none or holds no factor.
        //
        // Asked with null, HiGHS only reports whether it records a ray (`getDualRayInterface` and
        // `getPrimalRayInterface` touch nothing else then). With a ray recorded and a factor held, the call with an
        // array copies the ray HiGHS computed before, or computes it by one solve with the factor; the branch that runs
        // a solve of its own, which its assertion that a factor follows makes unsafe for a model the simplex method
        // does not reach, is taken only where one of the two is missing.
        template<typename H>
            requires(ElementHandle<H>)
        std::optional<IdTable<IdOf<H>, double>> recorded_ray(Backend& model)
        {
            Highs& highs = model.highs();
            bool has_ray = false;
            if (!is_answered(ask_ray<H>(highs, has_ray, nullptr)) || !has_ray || !highs.hasInvert())
            {
                return std::nullopt;
            }

            const std::span<const IdOf<H>> ids = live_ids<H>(model);
            std::vector<double> values(ids.size(), 0.0);
            if (!is_answered(ask_ray<H>(highs, has_ray, values.data())) || !has_ray)
            {
                return std::nullopt;
            }
            return IdTable<IdOf<H>, double>(std::vector<IdOf<H>>(ids.begin(), ids.end()), std::move(values));
        }

        // What HiGHS calls the element at `index`, a column below the count of columns and a row past it, as the
        // element of the model by id; absent for HiGHS's -1, no element.
        std::optional<BasisElement> element_at(const Backend& model, const HighsInt index)
        {
            if (index < 0)
            {
                return std::nullopt;
            }
            // Exact: not negative, by the test above.
            const auto place = static_cast<std::size_t>(index);
            const std::size_t columns = model.columns().live_count();
            DCHECK(place < columns + model.rows().live_count())
                << "highs should name an element below the " << columns + model.rows().live_count()
                << " columns and rows; it names " << place;
            if (place < columns)
            {
                return BasisElement{model.columns().id_at(Column{place})};
            }
            return BasisElement{model.rows().id_at(Row{place - columns})};
        }

        // `value`, a zero of either sign given as `0`: HiGHS negates the ends of a row, which turns a zero into `-0`.
        double without_negative_zero(const double value)
        {
            return value == 0.0 ? 0.0 : value;
        }

        // The end of `record` at `place`; absent where HiGHS marks it by an infinity: the number moves without limit.
        std::optional<RangingEnd> end_at(const Backend& model, const HighsRangingRecord& record,
                                         const std::size_t place)
        {
            DCHECK(place < record.value_.size() && place < record.objective_.size() && place < record.in_var_.size() &&
                   place < record.ou_var_.size())
                << "the place " << place << " should lie within the " << record.value_.size()
                << " entries of a record of the ranging";

            const double value = record.value_[place];
            if (!is_finite(value))
            {
                return std::nullopt;
            }
            return RangingEnd{
                .value = without_negative_zero(value),
                .objective = without_negative_zero(record.objective_[place]),
                .entering = element_at(model, record.in_var_[place]),
                .leaving = element_at(model, record.ou_var_[place]),
            };
        }

        // The two ends of `down` and `up` at `place`.
        RangingInterval interval_at(const Backend& model, const HighsRangingRecord& down, const HighsRangingRecord& up,
                                    const std::size_t place)
        {
            return RangingInterval{
                .down = end_at(model, down, place),
                .up = end_at(model, up, place),
            };
        }

        // The ranging of the elements of the kind of `H` that `held` holds, by id: a record per live element, at the
        // place HiGHS holds it.
        template<typename H>
            requires(ElementHandle<H>)
        IdTable<IdOf<H>, RangingOf<H>> ranging_side(const Backend& model, const HighsRanging& held)
        {
            const std::span<const IdOf<H>> ids = live_ids<H>(model);
            std::vector<RangingOf<H>> records;
            records.reserve(ids.size());
            for (std::size_t place = 0; place < ids.size(); ++place)
            {
                if constexpr (std::same_as<H, Variable>)
                {
                    records.push_back(VariableRanging{
                        .cost = interval_at(model, held.col_cost_dn, held.col_cost_up, place),
                        .bound = interval_at(model, held.col_bound_dn, held.col_bound_up, place),
                    });
                }
                else
                {
                    records.push_back(ConstraintRanging{
                        .bound = interval_at(model, held.row_bound_dn, held.row_bound_up, place),
                    });
                }
            }
            return IdTable<IdOf<H>, RangingOf<H>>(std::vector<IdOf<H>>(ids.begin(), ids.end()), std::move(records));
        }

        // Whether HiGHS holds what its ranging reads, of the last run: an optimal status, a basis, and the factor and
        // values of the simplex method at that basis. HiGHS asks only for the status and a simplex instance made for a
        // solve; `setBasis` keeps the status and drops the factor; and the barrier and the first-order methods leave
        // the simplex method's factor and values as an earlier run left them, beside the basis of the last. Both
        // methods count their iterations, which HiGHS zeroes at the start of each run.
        bool holds_ranging_basis(const Highs& highs)
        {
            const HighsInfo& info = highs.getInfo();
            return highs.getModelStatus() == HighsModelStatus::kOptimal && highs.getBasis().valid &&
                highs.hasInvert() && info.ipm_iteration_count <= 0 && info.pdlp_iteration_count <= 0;
        }

        // Whether the model holds a constraint with neither bound, whose reduction HiGHS cannot hand back where it
        // stops early (`HighsIis::compute` marks it dropped and returns every row; `HighsIis::setLp` asserts against
        // it). `O(constraints)`.
        bool holds_free_constraint(const Highs& highs)
        {
            const HighsLp& lp = highs.getLp();
            DCHECK(lp.row_lower_.size() == lp.row_upper_.size())
                << "highs should hold as many lower bounds of rows as upper, " << lp.row_lower_.size() << " and "
                << lp.row_upper_.size();
            for (std::size_t row = 0; row < lp.row_lower_.size() && row < lp.row_upper_.size(); ++row)
            {
                if (lp.row_lower_[row] <= -kHighsInf && lp.row_upper_[row] >= kHighsInf)
                {
                    return true;
                }
            }
            return false;
        }

        // The refusal of a search HiGHS's own code cannot take, before it is called; absent where it can.
        std::optional<IisError> refusal_before_search(const Highs& highs)
        {
            if ((highs.getOptions().iis_strategy & kIisStrategyIrreducible) == 0)
            {
                return std::nullopt;
            }
            // HiGHS reduces a subsystem on its continuous form, and asserts that the form is infeasible: a
            // mixed-integer model infeasible by its integrality alone would stop it there.
            if (highs.getLp().isMip())
            {
                return IisError::kReductionOfMixedInteger;
            }
            if (holds_free_constraint(highs))
            {
                return IisError::kFreeConstraint;
            }
            return std::nullopt;
        }

        // The members HiGHS names, at `indices` with the bounds `bounds`, as members by id, by increasing id: at most
        // one per live element of `table`. An element none of whose bounds is part of the subsystem, which HiGHS marks
        // free, is no member.
        template<typename H, typename P>
            requires(ElementHandle<H> && Index<P>)
        std::vector<IisMember<H>> members_of(const PositionTable<IdOf<H>, P>& table,
                                             const std::vector<HighsInt>& indices, const std::vector<HighsInt>& bounds)
        {
            DCHECK(indices.size() == bounds.size() && indices.size() <= table.live_count())
                << "highs should name each member once with its bounds; it names " << indices.size() << " with "
                << bounds.size() << " bounds, of " << table.live_count() << " elements";

            std::vector<IisMember<H>> members;
            members.reserve(indices.size());
            for (std::size_t member = 0; member < indices.size() && member < bounds.size(); ++member)
            {
                const HighsInt index = indices[member];
                DCHECK(index >= 0 && static_cast<std::size_t>(index) < table.live_count())
                    << "highs should name a member below the " << table.live_count() << " elements; it names " << index;
                if (bounds[member] == kIisBoundStatusFree)
                {
                    continue;
                }
                // Exact: not negative, by the check above.
                const P position{static_cast<std::size_t>(index)};
                members.push_back(IisMember<H>{
                    .handle = H(table.id_at(position)),
                    .bound = iis_bound_of(bounds[member]),
                });
            }
            std::ranges::sort(members, std::ranges::less{}, [](const IisMember<H>& member)
            {
                return id_of(member.handle);
            });
            return members;
        }

        // Whether HiGHS's own code takes the model for feasible where its search found no subsystem: a continuous
        // model with no row, whose only infeasibility would be the crossing bounds of a variable the light test
        // looks for (`Highs::getIisInterface`); and a model with no column, whose rows the light test reads each.
        bool is_feasible_without_subsystem(const Highs& highs)
        {
            const HighsLp& lp = highs.getLp();
            return lp.num_col_ == 0 || (lp.num_row_ == 0 && !lp.isMip());
        }

        // Why a search that found no subsystem found none, by what HiGHS answered: `status` its answer and `found` its
        // record. Absent where the model is found feasible.
        std::expected<std::optional<Iis>, IisError> without_subsystem(const Highs& highs, const HighsStatus status,
                                                                      const HighsIis& found)
        {
            if (is_feasible_without_subsystem(highs))
            {
                return std::optional<Iis>();
            }
            if (status == HighsStatus::kError)
            {
                return std::unexpected(found.status_ == kIisModelStatusTimeLimit ? IisError::kTimeLimit
                                                                                 : IisError::kUnsettled);
            }
            if (!found.valid_)
            {
                return std::unexpected(found.status_ == kIisModelStatusTimeLimit ? IisError::kTimeLimit
                                                                                 : IisError::kNotProven);
            }
            if (found.status_ != kIisModelStatusFeasible)
            {
                return std::unexpected(IisError::kNoneFound);
            }
            // HiGHS answers feasible where its last solve, or one of its own, found the model so, and where the
            // elastic form found no infeasibility in a model it holds infeasible, which it then leaves so marked.
            const HighsModelStatus outcome = highs.getModelStatus();
            if (outcome == HighsModelStatus::kOptimal || outcome == HighsModelStatus::kUnbounded)
            {
                return std::optional<Iis>();
            }
            return std::unexpected(IisError::kNotReproduced);
        }
    } // namespace

    std::optional<DualRay> Model::dual_ray()
    {
        std::optional<IdTable<ConstraintId, double>> recorded = recorded_ray<ConstraintId>(backend());
        if (!recorded.has_value())
        {
            return std::nullopt;
        }
        return DualRay(*std::move(recorded));
    }

    std::optional<PrimalRay> Model::primal_ray()
    {
        std::optional<IdTable<VariableId, double>> recorded = recorded_ray<Variable>(backend());
        if (!recorded.has_value())
        {
            return std::nullopt;
        }
        return PrimalRay(*std::move(recorded));
    }

    std::optional<Ranging> Model::ranging()
    {
        Backend& model = backend();
        Highs& highs = model.highs();
        if (!holds_ranging_basis(highs))
        {
            return std::nullopt;
        }
        // HiGHS reads the matrix column-wise and does not turn it (`HighsSparseMatrix::collectAj`). It cannot fail:
        // `Highs::ensureColwise` (`Highs.h`) converts and answers `kOk` whatever it holds.
        highs.ensureColwise();
        HighsRanging held;
        if (!is_answered(highs.getRanging(held)) || !held.valid)
        {
            return std::nullopt;
        }
        return Ranging(ranging_side<Variable>(model, held), ranging_side<ConstraintId>(model, held));
    }

    std::expected<std::optional<Iis>, IisError> Model::compute_iis()
    {
        Backend& model = backend();
        DCHECK(thread_stage() != ThreadStage::kSolving) << "called `Model::compute_iis` on a thread inside a solve";
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `Model::compute_iis` on a thread running a handler of a solve";

        Highs& highs = model.highs();
        if (const std::optional<IisError> refusal = refusal_before_search(highs))
        {
            return std::unexpected(*refusal);
        }
        // HiGHS forms the subsystem it found as a model of column starts whatever the orientation, and checks it in
        // the model's orientation (`HighsIis::setLp`, `HighsIis::lpDataOk`): for a row-wise matrix it would read
        // those starts as row starts, past their end. It cannot fail: `Highs::ensureColwise` (`Highs.h`) converts
        // and answers `kOk` whatever it holds.
        highs.ensureColwise();
        HighsIis found;
        HighsStatus status = HighsStatus::kError;
        {
            const SolvingScope solving;
            // HiGHS solves the model's subsystems with solvers of the model's options, `threads` among them.
            fit_thread_scheduler(highs.getOptions().threads);
            status = highs.getIis(found);
        }

        std::vector<IisMember<Variable>> variables;
        std::vector<IisMember<ConstraintId>> constraints;
        if (status != HighsStatus::kError && found.valid_)
        {
            variables = members_of<Variable>(model.columns(), found.col_index_, found.col_bound_);
            constraints = members_of<ConstraintId>(model.rows(), found.row_index_, found.row_bound_);
        }
        if (variables.empty() && constraints.empty())
        {
            return without_subsystem(highs, status, found);
        }
        return std::optional<Iis>(Iis(iis_reduction_of(found.status_), std::move(variables), std::move(constraints)));
    }
} // namespace hylix
