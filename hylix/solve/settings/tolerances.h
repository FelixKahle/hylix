// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The tolerances by which HiGHS judges a point: `ToleranceSettings`, of feasibility, of the residuals, of
/// optimality, the one tolerance that stands for them all, and the integrality of a mixed-integer model.
///
/// Each is a constant of the struct, a `Setting<double>`; the doc of each gives HiGHS's meaning, the range and the
/// default of HiGHS's record, and HiGHS's key. A tolerance is a size, never NaN.
///
/// The file uses `setting.h` of the library. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_TOLERANCES_H_B6770B4A_A857_47AC_BBDC_6D0F14C62139
#define HYLIX_SOLVE_SETTINGS_TOLERANCES_H_B6770B4A_A857_47AC_BBDC_6D0F14C62139

#include "hylix/solve/setting.h"

namespace hylix
{
    /// The tolerances by which HiGHS judges a point.
    struct ToleranceSettings
    {
        /// How far a point may break a bound of a variable or of a constraint and still be feasible; it also widens
        /// the bounds of a row of no variable, which HiGHS judges by it. The barrier method, IPX, takes the smaller
        /// of it and `kDualFeasibility` as its one tolerance of feasibility. From `1e-10` to infinity; `1e-7` by
        /// default. HiGHS's `primal_feasibility_tolerance`.
        static constexpr Setting<double> kPrimalFeasibility{"primal_feasibility_tolerance"};
        /// How far a reduced cost may lie on the wrong side of zero at a point still judged optimal. The barrier
        /// method takes the smaller of it and `kPrimalFeasibility` as its one tolerance of feasibility. From `1e-10` to
        /// infinity; `1e-7` by default. HiGHS's `dual_feasibility_tolerance`.
        static constexpr Setting<double> kDualFeasibility{"dual_feasibility_tolerance"};
        /// How far the activity HiGHS holds for a constraint may lie from the activity its point computes. From
        /// `1e-10` to infinity; `1e-7` by default. HiGHS's `primal_residual_tolerance`.
        static constexpr Setting<double> kPrimalResidual{"primal_residual_tolerance"};
        /// How far a reduced cost HiGHS holds may lie from the one its duals compute. From `1e-10` to infinity;
        /// `1e-7` by default. HiGHS's `dual_residual_tolerance`.
        static constexpr Setting<double> kDualResidual{"dual_residual_tolerance"};
        /// How far a point may break complementarity, and its primal and dual objectives lie apart, and still be
        /// judged optimal. From `1e-10` to infinity; `1e-7` by default. HiGHS's `optimality_tolerance`.
        static constexpr Setting<double> kOptimality{"optimality_tolerance"};
        /// The one tolerance for every measure of feasibility and optimality, where it differs from its default.
        /// HiGHS's check of a point then takes it for each of the five above, and, for a continuous model or a
        /// relaxation, for `kIntegrality` too. The barrier method, IPX, takes it as its tolerance of feasibility and
        /// a tenth of it as its tolerances of optimality and of the start of crossover, in place of
        /// `BarrierSettings`'s; the first-order methods take it for their tolerances of feasibility and of the gap.
        /// The simplex method does not read it. From `1e-10` to infinity; `1e-7` by default. HiGHS's `kkt_tolerance`.
        static constexpr Setting<double> kKkt{"kkt_tolerance"};
        /// How far the value of an integer variable may lie from an integer and still count as integral: HiGHS's
        /// integrality tolerance. The tree search judges the feasibility of a row by it too, and its check of a point
        /// of a model solved as mixed-integer takes it in place of `kPrimalFeasibility`. From `1e-10` to infinity;
        /// `1e-6` by default. HiGHS's `mip_feasibility_tolerance`.
        static constexpr Setting<double> kIntegrality{"mip_feasibility_tolerance"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_TOLERANCES_H_B6770B4A_A857_47AC_BBDC_6D0F14C62139
