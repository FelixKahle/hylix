// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a `HighsStatus` means, per kind of call: one small function for each, so that no call site decides for
/// itself.
///
/// HiGHS answers every call with `kOk`, `kWarning` or `kError`. A warning is accepted everywhere: HiGHS warns where
/// it drops a tiny coefficient and logs it, and the library documents that and reports nothing. What an error means
/// depends on the call:
///
/// - an edit whose data the library checked, `addRows`, `addCols`, `change…`, `pass…Name`: the library's
///   preconditions are meant to cover everything HiGHS refuses, so an error is a broken invariant of the library,
///   held by a `DCHECK`, `check_edit_accepted`;
/// - a read whose arguments the library checked, a coefficient at a row and a column: an error is a broken
///   invariant alike, `check_read_answered`;
/// - a query for something that may be absent, a name looked up: the error is the absence, `is_answered`.
///
/// The file uses `attributes.h` of the library, Abseil's checks, and HiGHS's `HighsStatus.h`. The backend and the
/// model's compiled half use it.

#ifndef HYLIX_BACKEND_HIGHS_STATUS_H_B505D55B_62F9_499C_9A83_9DE797EE5F25
#define HYLIX_BACKEND_HIGHS_STATUS_H_B505D55B_62F9_499C_9A83_9DE797EE5F25

#include "absl/log/check.h"
#include "highs/lp_data/HighsStatus.h"

#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// Holds that HiGHS accepted an edit whose data the library checked: it answered `kOk` or `kWarning`.
    ///
    /// @param status What HiGHS answered the edit.
    inline void check_edit_accepted([[maybe_unused]] const HighsStatus status)
    {
        DCHECK(status != HighsStatus::kError)
            << "highs should accept an edit whose data was checked; it answered " << highsStatusToString(status);
    }

    /// Holds that HiGHS answered a read whose arguments the library checked: it answered `kOk` or `kWarning`.
    ///
    /// @param status What HiGHS answered the read.
    inline void check_read_answered([[maybe_unused]] const HighsStatus status)
    {
        DCHECK(status != HighsStatus::kError)
            << "highs should answer a read whose arguments were checked; it answered " << highsStatusToString(status);
    }

    /// Whether HiGHS answered a query for something that may be absent: it answered `kOk` or `kWarning`.
    ///
    /// @param status What HiGHS answered the query.
    /// @return `false` where it answered `kError`, which for such a query means that what was asked for is absent.
    [[nodiscard]] inline bool is_answered(const HighsStatus status)
    {
        return status != HighsStatus::kError;
    }
} // namespace hylix

#endif // HYLIX_BACKEND_HIGHS_STATUS_H_B505D55B_62F9_499C_9A83_9DE797EE5F25
