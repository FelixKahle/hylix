// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The limits by which HiGHS reads the numbers of a model: `ModelLimitSettings`, the size at which a bound or a cost
/// is infinite, at which a coefficient is dropped as zero, and at which one is refused.
///
/// Each is a constant of the struct, a `Setting<double>`; the doc of each gives HiGHS's meaning, the range and the
/// default of HiGHS's record, and HiGHS's key. The preconditions of `Model` that name a model's infinite bound or
/// large matrix value read the live values of these settings: a change of one changes which bounds and which
/// coefficients a model takes from then on.
///
/// The file uses `setting.h` of the library. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_MODEL_LIMITS_H_5336165C_8BAD_4317_8397_50807BF7E3A7
#define HYLIX_SOLVE_SETTINGS_MODEL_LIMITS_H_5336165C_8BAD_4317_8397_50807BF7E3A7

#include "hylix/solve/setting.h"

namespace hylix
{
    /// The limits by which HiGHS reads the numbers of a model.
    struct ModelLimitSettings
    {
        /// The size at which a cost is infinite: HiGHS takes a cost of this size or more as infinite. From `1e15` to
        /// infinity; `1e20` by default. HiGHS's `infinite_cost`.
        static constexpr Setting<double> kInfiniteCost{"infinite_cost"};
        /// The size at which a bound is infinite: HiGHS takes a bound of this size or more on its outer side as no
        /// bound, and refuses one of this size or more on its inner side. From `1e15` to infinity; `1e20` by default.
        /// HiGHS's `infinite_bound`.
        static constexpr Setting<double> kInfiniteBound{"infinite_bound"};
        /// The size at which a coefficient is zero: HiGHS drops a coefficient of this size or less from the matrix.
        /// From `1e-12` to infinity; `1e-9` by default. HiGHS's `small_matrix_value`.
        static constexpr Setting<double> kSmallMatrixValue{"small_matrix_value"};
        /// The size at which a coefficient is refused: HiGHS refuses a coefficient of this size or more. From `1` to
        /// infinity; `1e15` by default. HiGHS's `large_matrix_value`.
        static constexpr Setting<double> kLargeMatrixValue{"large_matrix_value"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_MODEL_LIMITS_H_5336165C_8BAD_4317_8397_50807BF7E3A7
