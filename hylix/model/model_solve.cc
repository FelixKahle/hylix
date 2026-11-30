// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Solving a model: its `solve`, which runs HiGHS through the backend and reads the outcome, the point and the
// statistics the run left; and its handlers, of the log and of the incumbents.

#include <algorithm>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <stop_token>
#include <type_traits>
#include <utility>
#include <variant>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsInfo.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/conversions.h"
#include "hylix/backend/thread_stage.h"
#include "hylix/foundation/attributes.h"
#include "hylix/model/model.h"
#include "hylix/solve/events.h"
#include "hylix/solve/incumbent.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/run_positions.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/statistics.h"
#include "hylix/solve/stop_conditions.h"

namespace hylix
{
    namespace
    {
        // A count HiGHS reports, which it marks unknown with a negative number: 0 for unknown.
        template<typename N>
            requires(std::is_integral_v<N> && std::is_signed_v<N>)
        std::int64_t reported_count(const N count)
        {
            return std::max(std::int64_t{0}, std::int64_t{count});
        }

        // What the last run of `highs` did.
        SolveStatistics statistics_of(const Highs& highs)
        {
            const HighsInfo& info = highs.getInfo();
            SolveStatistics statistics{
                .run_time = Seconds{highs.getRunTime()},
                .simplex_iterations = reported_count(info.simplex_iteration_count),
                .barrier_iterations = reported_count(info.ipm_iteration_count),
                .crossover_iterations = reported_count(info.crossover_iteration_count),
                .first_order_iterations = reported_count(info.pdlp_iteration_count),
                .mip = std::nullopt,
            };
            if (highs.getLp().isMip() && info.mip_node_count >= 0)
            {
                statistics.mip = MipStatistics{
                    .progress =
                        MipProgress{
                            .nodes = info.mip_node_count,
                            .dual_bound = info.mip_dual_bound,
                            .gap = info.mip_gap,
                        },
                    .primal_dual_integral = info.primal_dual_integral,
                };
            }
            return statistics;
        }

        // The reason a condition of the caller's gives, which HiGHS reported as an interrupt.
        StopReason reason_of(const ConditionHeld held)
        {
            switch (held)
            {
            case ConditionHeld::kStopToken:
                return StopReason::kStopToken;
            case ConditionHeld::kDeadline:
                return StopReason::kDeadline;
            case ConditionHeld::kPollFunction:
                return StopReason::kPollFunction;
            case ConditionHeld::kNone:
                DCHECK(false) << "highs should report an interrupt only where a condition of the solve held";
                return StopReason::kUnknown;
            }
            HYLIX_UNREACHABLE();
        }

        // The condition of `conditions` that already holds, before a run: a token stopped or a deadline passed.
        std::optional<StopReason> condition_holding_before(const StopConditions& conditions)
        {
            if (conditions.token.stop_requested())
            {
                return StopReason::kStopToken;
            }
            if (conditions.deadline.has_value() && conditions.deadline->has_passed(std::chrono::steady_clock::now()))
            {
                return StopReason::kDeadline;
            }
            return std::nullopt;
        }

        // The answer of a solve that a condition ended before HiGHS ran: stopped, with no incumbent and no statistics.
        SolveResult stopped_before_run(const StopReason reason)
        {
            return SolveResult{
                .outcome =
                    Stopped{
                        .reason = reason,
                        .incumbent = std::nullopt,
                    },
                .statistics = {},
            };
        }

        // The error of a run HiGHS answered with one, under the meaning of its model status.
        SolveError error_of(const StatusMeaning& meaning)
        {
            if (const SolveError* const error = std::get_if<SolveError>(&meaning))
            {
                return *error;
            }
            return SolveError::kSolveError;
        }
    } // namespace

    std::expected<SolveResult, SolveError> Model::solve()
    {
        return solve(StopConditions{});
    }

    std::expected<SolveResult, SolveError> Model::solve(std::stop_token stop)
    {
        return solve(StopConditions{.token = std::move(stop)});
    }

    std::expected<SolveResult, SolveError> Model::solve(const StopConditions& conditions)
    {
        Backend& model = backend();
        DCHECK(thread_stage() != ThreadStage::kSolving) << "called `Model::solve` on a thread inside a solve";
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `Model::solve` on a thread running a handler of a solve";

        if (const std::optional<StopReason> reason = condition_holding_before(conditions))
        {
            return stopped_before_run(*reason);
        }

        HighsStatus status = HighsStatus::kError;
        {
            const SolvingScope solving;
            status = model.run(conditions);
        }
        return answer_of_run(status == HighsStatus::kError);
    }

    std::expected<SolveResult, SolveError> Model::answer_of_run(const bool answered_with_error)
    {
        const Highs& highs = backend().highs();
        const StatusMeaning meaning = meaning_of(highs.getModelStatus());
        if (answered_with_error || std::holds_alternative<SolveError>(meaning))
        {
            return std::unexpected(error_of(meaning));
        }

        return SolveResult{
            .outcome = outcome_of_run(),
            .statistics = statistics_of(highs),
        };
    }

    Outcome Model::outcome_of_run()
    {
        const Backend& model = backend();
        return std::visit(
            [this, &model]<typename M>
                requires(std::copyable<M>)
            ([[maybe_unused]] const M& held) -> Outcome
        {
            if constexpr (std::is_same_v<M, OptimalStatus>)
            {
                return Optimal{
                    .solution = point_of_run(),
                    .duals = duals_of_run(),
                };
            }
            else if constexpr (std::is_same_v<M, EmptyStatus>)
            {
                return answer_of_empty_model();
            }
            else if constexpr (std::is_same_v<M, StopReason>)
            {
                return Stopped{
                    .reason = held,
                    .incumbent = incumbent_of_run(),
                };
            }
            else if constexpr (std::is_same_v<M, InterruptStatus>)
            {
                return Stopped{
                    .reason = reason_of(model.condition_held()),
                    .incumbent = incumbent_of_run(),
                };
            }
            else if constexpr (std::is_same_v<M, SolveError>)
            {
                // `answer_of_run` answers an error before it asks for the outcome.
                HYLIX_UNREACHABLE();
            }
            else
            {
                return held;
            }
        },
            meaning_of(model.highs().getModelStatus()));
    }

    Solution Model::point_of_run() const
    {
        const Backend& model = backend();
        const Highs& highs = model.highs();
        const HighsSolution& point = highs.getSolution();
        const HighsLp& lp = highs.getLp();
        DCHECK(point.value_valid) << "highs should hold a point where a run left one";
        DCHECK(point.col_value.size() == model.columns().live_count() &&
               point.row_value.size() == model.rows().live_count())
            << "highs should hold a value per column and per row: it holds " << point.col_value.size() << " and "
            << point.row_value.size() << " for " << model.columns().live_count() << " and "
            << model.rows().live_count();

        return Solution(Solution::Parts{
            .positions = RunPositions(model.columns().positions(), model.rows().positions()),
            .values = point.col_value,
            .activities = point.row_value,
            .row_lower = lp.row_lower_,
            .row_upper = lp.row_upper_,
            .objective = highs.getInfo().objective_function_value,
        });
    }

    std::optional<Solution> Model::incumbent_of_run() const
    {
        const Highs& highs = backend().highs();
        if (highs.getInfo().primal_solution_status != kSolutionStatusFeasible || !highs.getSolution().value_valid)
        {
            return std::nullopt;
        }
        return point_of_run();
    }

    std::optional<DualSolution> Model::duals_of_run() const
    {
        const Backend& model = backend();
        const Highs& highs = model.highs();
        const HighsSolution& point = highs.getSolution();
        if (highs.getLp().isMip() || !point.dual_valid)
        {
            return std::nullopt;
        }
        DCHECK(point.col_dual.size() == model.columns().live_count() &&
               point.row_dual.size() == model.rows().live_count())
            << "highs should hold a dual per column and per row: it holds " << point.col_dual.size() << " and "
            << point.row_dual.size() << " for " << model.columns().live_count() << " and " << model.rows().live_count();

        return DualSolution(RunPositions(model.columns().positions(), model.rows().positions()), point.row_dual,
                            point.col_dual);
    }

    Outcome Model::answer_of_empty_model()
    {
        Backend& model = backend();
        const HighsLp& lp = model.highs().getLp();
        DCHECK(lp.num_col_ == 0) << "highs should report a model empty only where it has no column; it has "
                                 << lp.num_col_;

        // A row of no variable has the value 0, whatever its bounds. It holds where 0 lies within them widened by the
        // primal feasibility tolerance, strictly, as `processedBoundsFindsInfeasibility` takes bounds that cross by
        // less than it as met.
        const double tolerance = model.highs().getOptions().primal_feasibility_tolerance;
        for (HighsInt row = 0; row < lp.num_row_; ++row)
        {
            // Exact: a row index of HiGHS is not negative.
            const auto place = static_cast<std::size_t>(row);
            DCHECK(place < lp.row_lower_.size() && place < lp.row_upper_.size())
                << "the row " << place << " should lie within the " << lp.row_lower_.size() << " bounds highs holds";
            if (lp.row_lower_[place] >= tolerance || lp.row_upper_[place] <= -tolerance)
            {
                return Infeasible{};
            }
        }

        const std::span<const double> zeros = model.zero_activities();
        return Optimal{
            .solution = Solution(Solution::Parts{
                .positions = RunPositions(model.columns().positions(), model.rows().positions()),
                .values = {},
                .activities = zeros,
                .row_lower = lp.row_lower_,
                .row_upper = lp.row_upper_,
                .objective = lp.offset_,
            }),
            .duals = std::nullopt,
        };
    }

    void Model::on_log(LogHandler handler)
    {
        Backend& model = backend();
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `Model::on_log` on a thread running a handler of a solve";

        model.set_log_handler(std::move(handler));
    }

    void Model::on_incumbent(IncumbentHandler handler)
    {
        Backend& model = backend();
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `Model::on_incumbent` on a thread running a handler of a solve";

        model.set_incumbent_handler(std::move(handler));
    }

    void Model::clear_handlers()
    {
        Backend& model = backend();
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `Model::clear_handlers` on a thread running a handler of a solve";

        model.clear_handlers();
    }
} // namespace hylix
