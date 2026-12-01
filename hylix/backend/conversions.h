// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The library's values as HiGHS's, and back: the enums, each a `switch`, so that no conversion rests on the value
/// an enumerator happens to have; a count or a position as an index of HiGHS, with the bound every count of a
/// model stays below, `kCountLimit`; what a model status of HiGHS means for the outcome of a run, `meaning_of`; the
/// level of a line of HiGHS's log; and the bounds of a member of an infeasible subsystem and how far HiGHS proved it.
///
/// The file uses `position_table.h` of the backend, `variable_spec.h`, `objective_sense.h`, `basis.h`, `outcome.h`,
/// `solve_error.h`, `events.h`, `iis.h`, `typed_index.h`, `positions.h` and `attributes.h` of the library, Abseil's
/// checks, and HiGHS's `HConst.h`, `HighsIis.h` and `HighsInt.h`. The backend and the model's compiled half use it.

#ifndef HYLIX_BACKEND_CONVERSIONS_H_B3033EBC_9D9C_4624_8AD1_77B8DF3A8603
#define HYLIX_BACKEND_CONVERSIONS_H_B3033EBC_9D9C_4624_8AD1_77B8DF3A8603

#include <cstddef>
#include <variant>

#include "absl/log/check.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsIis.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/position_table.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/events.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/solve_error.h"

namespace hylix
{
    /// The bound every count of a model stays below, the ids ever given and the nonzeros: `2^31 - 1`, the count of
    /// positions a 32-bit index of HiGHS has. It is the table's own bound.
    inline constexpr std::size_t kCountLimit = PositionTable<VariableId, Column>::kIdLimit;

    /// The status of HiGHS that is `status`.
    ///
    /// @param status The status of a variable or a constraint in a basis.
    /// @return HiGHS's status.
    /// @pre `status` is an enumerator.
    [[nodiscard]] inline HighsBasisStatus highs_basis_status(const BasisStatus status)
    {
        DCHECK(is_enumerator(status)) << "called `highs_basis_status` with the status " << status
                                      << ", which is no enumerator";

        switch (status)
        {
        case BasisStatus::kAtLower:
            return HighsBasisStatus::kLower;
        case BasisStatus::kBasic:
            return HighsBasisStatus::kBasic;
        case BasisStatus::kAtUpper:
            return HighsBasisStatus::kUpper;
        case BasisStatus::kFreeAtZero:
            return HighsBasisStatus::kZero;
        case BasisStatus::kNonbasic:
            return HighsBasisStatus::kNonbasic;
        }
        HYLIX_UNREACHABLE();
    }

    /// The status of the library that is `status`, HiGHS's.
    ///
    /// @param status HiGHS's status of a variable or a constraint in a basis.
    /// @return The library's status.
    /// @pre `status` is an enumerator.
    [[nodiscard]] inline BasisStatus basis_status_of(const HighsBasisStatus status)
    {
        DCHECK(static_cast<unsigned int>(status) <= static_cast<unsigned int>(HighsBasisStatus::kNonbasic))
            << "called `basis_status_of` with the status " << static_cast<unsigned int>(status)
            << " of highs, which is no enumerator";

        switch (status)
        {
        case HighsBasisStatus::kLower:
            return BasisStatus::kAtLower;
        case HighsBasisStatus::kBasic:
            return BasisStatus::kBasic;
        case HighsBasisStatus::kUpper:
            return BasisStatus::kAtUpper;
        case HighsBasisStatus::kZero:
            return BasisStatus::kFreeAtZero;
        case HighsBasisStatus::kNonbasic:
            return BasisStatus::kNonbasic;
        }
        HYLIX_UNREACHABLE();
    }

    /// `value`, a count or a position of a model, as an index of HiGHS.
    ///
    /// @param value The count or the position.
    /// @return The same number as a `HighsInt`.
    /// @pre `value` is below `kCountLimit`.
    [[nodiscard]] inline HighsInt as_highs_index(const std::size_t value)
    {
        DCHECK(value < kCountLimit) << "called `as_highs_index` with " << value << ", not below " << kCountLimit;

        // Exact: below `2^31 - 1` by the check above.
        return static_cast<HighsInt>(value);
    }

    /// The kind of HiGHS that is `type`.
    ///
    /// @param type The kind of a variable.
    /// @return `HighsVarType::kContinuous` or `HighsVarType::kInteger`.
    [[nodiscard]] inline HighsVarType highs_variable_type(const VariableType type)
    {
        switch (type)
        {
        case VariableType::kContinuous:
            return HighsVarType::kContinuous;
        case VariableType::kInteger:
            return HighsVarType::kInteger;
        }
        HYLIX_UNREACHABLE();
    }

    /// The kind of a variable that HiGHS's `kind` is.
    ///
    /// @param kind A kind of HiGHS.
    /// @return `VariableType::kContinuous` or `VariableType::kInteger`.
    /// @pre `kind` is `HighsVarType::kContinuous` or `HighsVarType::kInteger`, the two kinds the library gives a
    ///     variable.
    [[nodiscard]] inline VariableType variable_type_of(const HighsVarType kind)
    {
        DCHECK(kind == HighsVarType::kContinuous || kind == HighsVarType::kInteger)
            << "called `variable_type_of` with the kind " << static_cast<int>(kind)
            << " of highs, which is neither continuous nor integer";

        return kind == HighsVarType::kInteger ? VariableType::kInteger : VariableType::kContinuous;
    }

    /// The sense of HiGHS that is `sense`.
    ///
    /// @param sense The sense of an objective.
    /// @return `ObjSense::kMinimize` or `ObjSense::kMaximize`.
    [[nodiscard]] inline ObjSense highs_objective_sense(const ObjectiveSense sense)
    {
        switch (sense)
        {
        case ObjectiveSense::kMinimize:
            return ObjSense::kMinimize;
        case ObjectiveSense::kMaximize:
            return ObjSense::kMaximize;
        }
        HYLIX_UNREACHABLE();
    }

    /// The sense of an objective that HiGHS's `sense` is.
    ///
    /// @param sense A sense of HiGHS.
    /// @return `ObjectiveSense::kMinimize` or `ObjectiveSense::kMaximize`.
    [[nodiscard]] inline ObjectiveSense objective_sense_of(const ObjSense sense)
    {
        switch (sense)
        {
        case ObjSense::kMinimize:
            return ObjectiveSense::kMinimize;
        case ObjSense::kMaximize:
            return ObjectiveSense::kMaximize;
        }
        HYLIX_UNREACHABLE();
    }

    /// A run HiGHS reports optimal: the library reads the point.
    struct OptimalStatus
    {
    };

    /// A run of a model with no column, which HiGHS reports empty whatever its rows: the library answers it.
    struct EmptyStatus
    {
    };

    /// A run a condition of the caller's stopped: which one, the library recorded when it asked HiGHS to stop.
    struct InterruptStatus
    {
    };

    /// What a model status of HiGHS means for the outcome of a run: an optimum, an empty model, an answer with no
    /// point, a stop for a reason of HiGHS's own, a stop the library asked for, or a failure.
    using StatusMeaning = std::variant<OptimalStatus, EmptyStatus, Infeasible, Unbounded, InfeasibleOrUnbounded,
                                       StopReason, InterruptStatus, SolveError>;

    /// What `status` means for the outcome of a run.
    ///
    /// Every limit of the tree search, on its nodes, its stall nodes, its leaves or its improving solutions, is one
    /// status of HiGHS, `kSolutionLimit`, which means `StopReason::kSearchLimit`. `kHighsInterrupt`, which HiGHS sets
    /// on an instance of its own search that another instance ended, means `StopReason::kUnknown`. `kMemoryLimit`,
    /// which HiGHS answers with an error and no point, is a `SolveError`.
    ///
    /// @param status The model status of the run.
    /// @return Its meaning.
    [[nodiscard]] inline StatusMeaning meaning_of(const HighsModelStatus status)
    {
        switch (status)
        {
        case HighsModelStatus::kOptimal:
            return OptimalStatus{};
        case HighsModelStatus::kModelEmpty:
            return EmptyStatus{};
        case HighsModelStatus::kInfeasible:
            return Infeasible{};
        case HighsModelStatus::kUnbounded:
            return Unbounded{};
        case HighsModelStatus::kUnboundedOrInfeasible:
            return InfeasibleOrUnbounded{};
        case HighsModelStatus::kTimeLimit:
            return StopReason::kTimeLimit;
        case HighsModelStatus::kIterationLimit:
            return StopReason::kIterationLimit;
        case HighsModelStatus::kObjectiveBound:
            return StopReason::kObjectiveBound;
        case HighsModelStatus::kObjectiveTarget:
            return StopReason::kObjectiveTarget;
        case HighsModelStatus::kSolutionLimit:
            return StopReason::kSearchLimit;
        case HighsModelStatus::kUnknown:
        case HighsModelStatus::kHighsInterrupt:
            return StopReason::kUnknown;
        case HighsModelStatus::kInterrupt:
            return InterruptStatus{};
        case HighsModelStatus::kNotset:
            return SolveError::kNoStatus;
        case HighsModelStatus::kLoadError:
            return SolveError::kLoadError;
        case HighsModelStatus::kModelError:
            return SolveError::kModelError;
        case HighsModelStatus::kPresolveError:
            return SolveError::kPresolveError;
        case HighsModelStatus::kSolveError:
            return SolveError::kSolveError;
        case HighsModelStatus::kPostsolveError:
            return SolveError::kPostsolveError;
        case HighsModelStatus::kMemoryLimit:
            return SolveError::kMemoryLimit;
        }
        HYLIX_UNREACHABLE();
    }

    /// The level of a line of HiGHS's log of the kind `type`.
    ///
    /// @param type The kind HiGHS gave the line.
    /// @return Its level.
    [[nodiscard]] inline LogLevel log_level_of(const HighsLogType type)
    {
        switch (type)
        {
        case HighsLogType::kInfo:
            return LogLevel::kInfo;
        case HighsLogType::kDetailed:
            return LogLevel::kDetailed;
        case HighsLogType::kVerbose:
            return LogLevel::kVerbose;
        case HighsLogType::kWarning:
            return LogLevel::kWarning;
        case HighsLogType::kError:
            return LogLevel::kError;
        }
        HYLIX_UNREACHABLE();
    }

    /// The bounds of a member of a subsystem that HiGHS's `status` names.
    ///
    /// @param status HiGHS's status of the bounds of a member: lower, upper or boxed.
    /// @return Which bounds are part of the subsystem: `kBoth` for boxed.
    /// @pre `status` is lower, upper or boxed: a member whose status is free has no bound in the subsystem and is no
    ///     member of the library's, and HiGHS reports none dropped or of no status.
    [[nodiscard]] inline IisBound iis_bound_of(const HighsInt status)
    {
        DCHECK(status == kIisBoundStatusLower || status == kIisBoundStatusUpper || status == kIisBoundStatusBoxed)
            << "called `iis_bound_of` with the status " << status << " of highs, which is no bound of a member";

        // Exact: HiGHS's enum of a bound's status has `int` for its type, and a status it reports is one of its values.
        switch (static_cast<IisBoundStatus>(status))
        {
        case kIisBoundStatusLower:
            return IisBound::kLower;
        case kIisBoundStatusUpper:
            return IisBound::kUpper;
        case kIisBoundStatusBoxed:
            return IisBound::kBoth;
        case kIisBoundStatusDropped:
        case kIisBoundStatusNull:
        case kIisBoundStatusFree:
            break;
        }
        HYLIX_UNREACHABLE();
    }

    /// How far HiGHS proved a subsystem it reports, by its `status`.
    ///
    /// @param status HiGHS's status of a subsystem it found: irreducible, reducible, or stopped by its time limit.
    /// @return The reduction: `kNotReduced` for reducible.
    /// @pre `status` is irreducible, reducible or time limit: HiGHS reports a subsystem under no other.
    [[nodiscard]] inline IisReduction iis_reduction_of(const HighsInt status)
    {
        DCHECK(status == kIisModelStatusIrreducible || status == kIisModelStatusReducible ||
               status == kIisModelStatusTimeLimit)
            << "called `iis_reduction_of` with the status " << status << " of highs, under which it reports no "
            << "subsystem";

        // Exact: a status HiGHS reports of a subsystem is one of the values of its enum.
        switch (static_cast<IisModelStatus>(status))
        {
        case kIisModelStatusIrreducible:
            return IisReduction::kIrreducible;
        case kIisModelStatusReducible:
            return IisReduction::kNotReduced;
        case kIisModelStatusTimeLimit:
            return IisReduction::kStoppedByTimeLimit;
        case kIisModelStatusFeasible:
        case kIisModelStatusUnknown:
            break;
        }
        HYLIX_UNREACHABLE();
    }
} // namespace hylix

#endif // HYLIX_BACKEND_CONVERSIONS_H_B3033EBC_9D9C_4624_8AD1_77B8DF3A8603
