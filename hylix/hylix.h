// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// hylix: a typed wrapper around the HiGHS solver.
///
/// This header is the map of the library and the one header a user includes. It includes the headers of what the
/// library lends, which are the lent file set of the build, and nothing else. Every name of the library is declared in
/// the namespace `hylix`, whatever folder its header stands in, so a header is interface exactly where this file
/// includes it. A header of the implementation set, such as `attributes.h`, is no interface, though its names stand
/// beside the library's: this file does not include it, and the lent headers include it only for what they use.
///
/// No header this file reaches includes a header of HiGHS.
///
/// It lends: what a type's printing hook writes into, `StringifySink`, so that a key of the user's own type names the
/// elements of a map by its `AbslStringify`, and the one way a number prints, `foundation/printing.h`; the number of
/// the library and the infinite bound, `foundation/number.h`; the ids of variables and constraints,
/// `foundation/typed_index.h`; a run of consecutive ids, `foundation/id_block.h`; the expressions: what one is,
/// `expression/linear_expression.h`, the variable, `expression/variable.h`, binary variables and literals,
/// `expression/literal.h`, the term, `expression/term.h`, the owning expression, `expression/lin_expr.h`, the
/// operators, `expression/arithmetic.h`, `sum`, `expression/summation.h`, `dot`, `expression/weighted_sum.h`, and the
/// value at a point, `expression/evaluation.h`; the constraints: the interval of a row or a variable,
/// `constraint/bounds.h`, the constraint, `constraint/linear_constraint.h`, the comparisons that build one,
/// `constraint/comparison.h`, and logic over binaries, `constraint/logic.h`; the collections: what a collection lends
/// per element, `collection/handle.h`, the shape of an array and the arguments of its subscript,
/// `collection/extents.h`, the array, `collection/grid.h`, the weights of an array given with their shape,
/// `collection/shaped_coefficients.h`, the map, `collection/keyed.h`, every combination of several ranges,
/// `collection/product.h`, and the names of the arrays and maps of variables and constraints,
/// `collection/collections.h`; the matrix: where a variable and a constraint stand in HiGHS and an array of HiGHS's
/// indices read as positions, `matrix/positions.h`, an entry of a vector, `matrix/entry.h`, the lookup from an id to
/// its position, `matrix/id_positions.h`, a compressed matrix known to be well formed, `matrix/compressed_matrix.h`,
/// one vector of HiGHS's matrix by position or by id, `matrix/vector_entries.h`, and HiGHS's matrix row-wise,
/// `matrix/rowwise_matrix.h`, and column-wise, `matrix/columnwise_matrix.h`; the model: what a variable is made with,
/// `model/variable_spec.h`, the sense of the objective, `model/objective_sense.h`, why an indicator is refused,
/// `model/indicator_refusal.h`, why a model's file is refused, `model/file_error.h`, and the model itself,
/// `model/model.h`; solving: how many threads a run may use, `solve/thread_count.h`, a limit and the unit of time,
/// `solve/limit.h`, the method, `solve/method.h`, the switch HiGHS may choose, `solve/on_off_choose.h`, a set of flags,
/// `solve/flags.h`, the typed setting, `solve/setting.h`, and the families of settings: of a run,
/// `solve/settings/run.h`, of the log, `solve/settings/log.h`, of the tree search, `solve/settings/mip.h`, the
/// tolerances, `solve/settings/tolerances.h`, the limits of a model's numbers, `solve/settings/model_limits.h`, of the
/// simplex method, `solve/settings/simplex.h`, of the barrier method, `solve/settings/barrier.h`, of the first-order
/// methods, `solve/settings/first_order.h`, of presolve, `solve/settings/presolve.h`, and of the search for an
/// infeasible subsystem, `solve/settings/iis.h`; the log handler, `solve/events.h`, the incumbent handler,
/// `solve/incumbent.h`, the statistics, `solve/statistics.h`, the conditions that stop a solve,
/// `solve/stop_conditions.h`, the error of a solve, `solve/solve_error.h`, the solutions, `solve/solution.h`, and the
/// outcomes, `solve/outcome.h`; what a run leaves besides its point: the rays of a model with no optimum,
/// `solve/ray.h`, the ranging of an optimal basis, `solve/ranging.h`, and an irreducible infeasible subsystem,
/// `solve/iis.h`; the assessment of a point, `solve/point_assessment.h`; and the version of the HiGHS the library
/// holds, `highs_version.h`.

/// @mainpage hylix
///
/// A typed C++23 wrapper around the HiGHS solver: linear and mixed-integer programs written as expressions over typed
/// handles, solved by HiGHS, with every outcome and every setting a type.
///
/// A program includes one header, `hylix/hylix.h`. Start at `hylix::Model`, in `hylix/model/model.h`: every member is
/// declared there with its contract, and each `@pre` is a condition a build with assertions checks. The tutorial, the
/// guides by task and the explanation of the design are the Markdown pages of the repository, under `docs/`; this
/// reference is generated from the headers and says what each type and function guarantees.

#ifndef HYLIX_HYLIX_H_53442EB8_19AF_413E_A431_F32C785F228F
#define HYLIX_HYLIX_H_53442EB8_19AF_413E_A431_F32C785F228F

#include "hylix/collection/collections.h"         // IWYU pragma: export
#include "hylix/collection/extents.h"             // IWYU pragma: export
#include "hylix/collection/grid.h"                // IWYU pragma: export
#include "hylix/collection/handle.h"              // IWYU pragma: export
#include "hylix/collection/keyed.h"               // IWYU pragma: export
#include "hylix/collection/product.h"             // IWYU pragma: export
#include "hylix/collection/shaped_coefficients.h" // IWYU pragma: export
#include "hylix/constraint/bounds.h"              // IWYU pragma: export
#include "hylix/constraint/comparison.h"          // IWYU pragma: export
#include "hylix/constraint/linear_constraint.h"   // IWYU pragma: export
#include "hylix/constraint/logic.h"               // IWYU pragma: export
#include "hylix/expression/arithmetic.h"          // IWYU pragma: export
#include "hylix/expression/evaluation.h"          // IWYU pragma: export
#include "hylix/expression/lin_expr.h"            // IWYU pragma: export
#include "hylix/expression/linear_expression.h"   // IWYU pragma: export
#include "hylix/expression/literal.h"             // IWYU pragma: export
#include "hylix/expression/summation.h"           // IWYU pragma: export
#include "hylix/expression/term.h"                // IWYU pragma: export
#include "hylix/expression/variable.h"            // IWYU pragma: export
#include "hylix/expression/weighted_sum.h"        // IWYU pragma: export
#include "hylix/foundation/id_block.h"            // IWYU pragma: export
#include "hylix/foundation/number.h"              // IWYU pragma: export
#include "hylix/foundation/printing.h"            // IWYU pragma: export
#include "hylix/foundation/typed_index.h"         // IWYU pragma: export
#include "hylix/highs_version.h"                  // IWYU pragma: export
#include "hylix/matrix/columnwise_matrix.h"       // IWYU pragma: export
#include "hylix/matrix/compressed_matrix.h"       // IWYU pragma: export
#include "hylix/matrix/entry.h"                   // IWYU pragma: export
#include "hylix/matrix/id_positions.h"            // IWYU pragma: export
#include "hylix/matrix/positions.h"               // IWYU pragma: export
#include "hylix/matrix/rowwise_matrix.h"          // IWYU pragma: export
#include "hylix/matrix/vector_entries.h"          // IWYU pragma: export
#include "hylix/model/file_error.h"               // IWYU pragma: export
#include "hylix/model/indicator_refusal.h"        // IWYU pragma: export
#include "hylix/model/model.h"                    // IWYU pragma: export
#include "hylix/model/objective_sense.h"          // IWYU pragma: export
#include "hylix/model/variable_spec.h"            // IWYU pragma: export
#include "hylix/solve/assignment.h"               // IWYU pragma: export
#include "hylix/solve/basis.h"                    // IWYU pragma: export
#include "hylix/solve/events.h"                   // IWYU pragma: export
#include "hylix/solve/flags.h"                    // IWYU pragma: export
#include "hylix/solve/iis.h"                      // IWYU pragma: export
#include "hylix/solve/incumbent.h"                // IWYU pragma: export
#include "hylix/solve/limit.h"                    // IWYU pragma: export
#include "hylix/solve/method.h"                   // IWYU pragma: export
#include "hylix/solve/on_off_choose.h"            // IWYU pragma: export
#include "hylix/solve/outcome.h"                  // IWYU pragma: export
#include "hylix/solve/point_assessment.h"         // IWYU pragma: export
#include "hylix/solve/ranging.h"                  // IWYU pragma: export
#include "hylix/solve/ray.h"                      // IWYU pragma: export
#include "hylix/solve/setting.h"                  // IWYU pragma: export
#include "hylix/solve/settings/barrier.h"         // IWYU pragma: export
#include "hylix/solve/settings/first_order.h"     // IWYU pragma: export
#include "hylix/solve/settings/iis.h"             // IWYU pragma: export
#include "hylix/solve/settings/log.h"             // IWYU pragma: export
#include "hylix/solve/settings/mip.h"             // IWYU pragma: export
#include "hylix/solve/settings/model_limits.h"    // IWYU pragma: export
#include "hylix/solve/settings/presolve.h"        // IWYU pragma: export
#include "hylix/solve/settings/run.h"             // IWYU pragma: export
#include "hylix/solve/settings/simplex.h"         // IWYU pragma: export
#include "hylix/solve/settings/tolerances.h"      // IWYU pragma: export
#include "hylix/solve/solution.h"                 // IWYU pragma: export
#include "hylix/solve/solve_error.h"              // IWYU pragma: export
#include "hylix/solve/statistics.h"               // IWYU pragma: export
#include "hylix/solve/stop_conditions.h"          // IWYU pragma: export
#include "hylix/solve/thread_count.h"             // IWYU pragma: export

/// The library: what a user of hylix names.
namespace hylix
{
} // namespace hylix

#endif // HYLIX_HYLIX_H_53442EB8_19AF_413E_A431_F32C785F228F
