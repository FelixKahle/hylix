// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of a run: `RunSettings`, its time limit, its count of threads, its random seed, its method, whether it
/// presolves, runs in parallel, crosses over, relaxes the integers and starts warm, the bound and the target of the
/// objective that end it early, whether it may end without telling infeasible from unbounded, and the powers of two it
/// scales the model by.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key for the reader who knows HiGHS. A fresh model has
/// HiGHS's defaults.
///
/// HiGHS's option `ranging` is withheld: it adds ranging to a solution file HiGHS writes, and ranging is a typed
/// read of the model's own.
///
/// The file uses `setting.h`, `setting_codecs.h`, `limit.h`, `thread_count.h`, `method.h` and `on_off_choose.h` of the
/// library. The map
/// `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_RUN_H_969912F7_73E4_4088_BBF2_BBCDB07CA0BD
#define HYLIX_SOLVE_SETTINGS_RUN_H_969912F7_73E4_4088_BBF2_BBCDB07CA0BD

#include <cstdint>
#include <optional>

#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/thread_count.h"

namespace hylix
{
    /// The settings of a run of the solver.
    struct RunSettings
    {
        /// How long a run may take, counted by HiGHS from the start of each run; a run that reaches it ends
        /// `Stopped` with `StopReason::kTimeLimit`. At least 0 seconds; no limit by default. HiGHS's `time_limit`.
        static constexpr Setting<Limit<Seconds>> kTimeLimit{"time_limit"};
        /// How many threads a run may use, the solving thread included; absent for HiGHS's own choice. HiGHS keeps
        /// one scheduler of threads per thread that solves, made at a size that then stays. A model that sets a count
        /// has the solving thread's scheduler made of that count before its run: where the thread has one of another
        /// count, the library ends it, joining its workers, and starts the workers of the new one, so models of
        /// different counts solved in turn on one thread pay that at each turn, and models of one count pay nothing.
        /// A model that sets no count runs on what the thread has: a scheduler an earlier run left, of whatever count,
        /// or one HiGHS makes of its own choice, the physical cores the process may use
        /// (`ThreadCount::physical_cores`). When a thread that solved ends, its scheduler is ended and its workers
        /// joined. A count the system cannot start that many threads for ends the program inside HiGHS, as a failed
        /// allocation does. Any `ThreadCount`; absent by default, which HiGHS writes as 0, and so does
        /// `set(kThreads, {})`. HiGHS's `threads`.
        static constexpr Setting<std::optional<ThreadCount>> kThreads{"threads"};
        /// The seed of HiGHS's random choices, so that two runs of one model with one seed take the same path. From 0
        /// to 2147483647; 0 by default. HiGHS's `random_seed`.
        static constexpr Setting<std::int32_t> kRandomSeed{"random_seed"};
        /// The method that solves a continuous model. `Method::kChoose` by default. HiGHS's `solver`.
        static constexpr Setting<Method> kMethod{"solver"};
        /// Whether a run presolves the model first. HiGHS presolves unless this is `kOff`: `kChoose` and `kOn` do
        /// the same. `kChoose` by default. HiGHS's `presolve`.
        static constexpr Setting<OnOffChoose> kPresolve{"presolve"};
        /// Whether the tree search of a mixed-integer model runs several workers: under `kOff` it runs one; under
        /// `kChoose` and `kOn`, which do the same, as many as the run's threads, `kThreads`. No other
        /// method of this build acts on it: the simplex method only says in its log that it runs serial under `kOn`,
        /// and runs in parallel by `SimplexSettings::kStrategy` alone. `kChoose` by default. HiGHS's `parallel`.
        static constexpr Setting<OnOffChoose> kParallel{"parallel"};
        /// Whether the barrier method is followed by a crossover to a basis: under `kOn` always, under `kChoose` only
        /// where the barrier method ends imprecise, under `kOff` never. Where no crossover runs, the barrier method
        /// ends by its own tolerances, not by `BarrierSettings::kCrossoverStartTolerance`. `kOn` by default. HiGHS's
        /// `run_crossover`.
        static constexpr Setting<OnOffChoose> kCrossover{"run_crossover"};
        /// Whether a mixed-integer model is solved as its relaxation: every integer variable taken as continuous.
        /// `false` by default. HiGHS's `solve_relaxation`.
        static constexpr Setting<bool> kSolveRelaxation{"solve_relaxation"};
        /// Whether a run starts from the basis and the point HiGHS holds: those the last run left, or those set by
        /// `Model::set_start` and `Model::set_basis`. Where it is `false` every run starts cold, and drops a start
        /// or a basis set before it, as `Model::discard_start` does. `true` by default. HiGHS's `use_warm_start`.
        static constexpr Setting<bool> kUseWarmStart{"use_warm_start"};
        /// A bound on the objective past which a run need not look. The dual simplex method of a minimised
        /// continuous model ends the run `Stopped` with `StopReason::kObjectiveBound` where its dual objective lies
        /// above it, which proves no point lies below it; it checks between its iterations, after a factorisation,
        /// so a run whose dual objective passes the bound only at its optimum ends optimal. Of a maximised model it
        /// does nothing, and a run that presolves solves the presolved model without it. The tree search of a
        /// mixed-integer model prunes each node whose bound does not lie below it, in the objective as the search
        /// minimises it: the negated objective where the model is maximised. The search keeps every point it finds
        /// all the same, so its answer may lie past the bound. No other method reads it. Any number HiGHS's record
        /// takes, from minus to plus infinity; no bound by default, which HiGHS writes as plus infinity. HiGHS's
        /// `objective_bound`.
        static constexpr Setting<Limit<double>> kObjectiveBound{"objective_bound"};
        /// A target for the objective that ends the tree search of a mixed-integer model once it has a point that
        /// reaches it: an objective below it where the model is minimised, above it where it is maximised. The run
        /// ends `Stopped` with `StopReason::kObjectiveTarget`. No other method acts on it. Any number HiGHS's record
        /// takes, from minus to plus infinity; no target by default, which HiGHS writes as minus infinity. HiGHS's
        /// `objective_target`.
        static constexpr Setting<Limit<double>, LimitNoneAsNegativeInfinity> kObjectiveTarget{"objective_target"};
        /// Whether a run may end `InfeasibleOrUnbounded` where it has learned that the model has no optimum but not
        /// which of the two holds. Where it is `false`, the simplex and the barrier method work on to tell them
        /// apart. `false` by default. HiGHS's `allow_unbounded_or_infeasible`.
        static constexpr Setting<bool> kAllowInfeasibleOrUnbounded{"allow_unbounded_or_infeasible"};
        /// The exponent of the power of two a run multiplies the costs and the objective's constant by, and divides
        /// out of its answer again. A run whose scaled costs would pass the infinite cost is refused: `solve` answers
        /// `SolveError::kNoStatus`. From -511 to 511, narrower than HiGHS's record, which takes any `std::int32_t`:
        /// HiGHS multiplies the objective's constant by the product of both scales' powers of two and divides it
        /// again, and within the range each of the two powers, their product and the inverses are normal `double`s,
        /// so scaling and unscaling are exact for every value whose scaled form is a normal `double` itself. Beyond
        /// it a factor is 0, subnormal or infinite, and a zero of the model becomes a NaN that stays in HiGHS's model
        /// after the run. 0, no scaling, by default. HiGHS's `user_objective_scale`.
        static constexpr Setting<std::int32_t, CountWithin<-511, 511>> kObjectiveScaleExponent{"user_objective_scale"};
        /// The exponent of the power of two a run multiplies the bounds of the continuous variables and of the
        /// constraints by, with the costs of the integer variables and the objective's constant, and divides out of
        /// its answer again. A run whose scaled bounds would pass the infinite bound is refused: `solve` answers
        /// `SolveError::kNoStatus`. From -511 to 511, narrower than HiGHS's record, for the reason
        /// `kObjectiveScaleExponent` gives. 0, no scaling, by default. HiGHS's `user_bound_scale`.
        static constexpr Setting<std::int32_t, CountWithin<-511, 511>> kBoundScaleExponent{"user_bound_scale"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_RUN_H_969912F7_73E4_4088_BBF2_BBCDB07CA0BD
