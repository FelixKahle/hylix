// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The body of `Model::solve` of a polled function, which hands the function to the solve of stop conditions.
///
/// It is a part of `model.h`, which includes it after the class and is the one file that does: each member is declared
/// in the class, with its contract, and defined here. It uses `model.h` and what the class uses.

#ifndef HYLIX_MODEL_MODEL_SOLVE_H_FD455D7E_76BE_471C_A149_127578FB521E
#define HYLIX_MODEL_MODEL_SOLVE_H_FD455D7E_76BE_471C_A149_127578FB521E

#include <cstddef>
#include <expected>
#include <optional>

#include "hylix/foundation/attributes.h"
#include "hylix/model/model.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/stop_conditions.h"

namespace hylix
{
    template<typename F>
        requires(PollFunction<F>)
    std::expected<SolveResult, SolveError> Model::solve(F&& poll) HYLIX_LIFETIME_BOUND
    {
        return solve(borrowing_poll(poll));
    }
} // namespace hylix

#endif // HYLIX_MODEL_MODEL_SOLVE_H_FD455D7E_76BE_471C_A149_127578FB521E
