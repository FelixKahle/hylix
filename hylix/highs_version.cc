// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <cstdint>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/util/HighsInt.h"

#include "hylix/highs_version.h"

// An index of HiGHS has 32 bits. The library converts between its own
// `std::size_t` and HiGHS's index at the edge of its compiled files, and lends
// HiGHS's index arrays as arrays of 32-bit numbers. The build sets HiGHS's
// `HIGHSINT64` off; this holds a build that does not.
static_assert(sizeof(HighsInt) == sizeof(std::int32_t), "hylix is written for a HiGHS whose HighsInt has 32 bits");

namespace hylix
{
    namespace
    {
        // One number of HiGHS's version as a count.
        std::size_t version_number(const HighsInt number)
        {
            DCHECK(number >= 0) << "a number of the version of highs should not be negative; it is " << number;

            // Not negative, by the check above, so the cast is exact.
            return static_cast<std::size_t>(number);
        }
    } // namespace

    HighsVersion linked_highs_version()
    {
        return HighsVersion{
            .major = version_number(highsVersionMajor()),
            .minor = version_number(highsVersionMinor()),
            .patch = version_number(highsVersionPatch()),
        };
    }
} // namespace hylix
