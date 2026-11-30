// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A point of values by variable, for the tests that evaluate an expression without a solver: `TestPoint`.
///
/// The file uses `variable.h` of the library, and Abseil's checks. The tests of `evaluate` use it.

#ifndef HYLIX_TESTING_TEST_POINT_H_7092A9AC_040B_4403_B22D_624949B18819
#define HYLIX_TESTING_TEST_POINT_H_7092A9AC_040B_4403_B22D_624949B18819

#include <cstddef>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "hylix/expression/variable.h"

namespace hylix::testing
{
    /// A value for each of the variables of the ids `0` to `size - 1`, as a test writes them: a `Point`.
    ///
    /// Copyable and movable.
    class TestPoint
    {
    public:
        /// The point of the value `values[i]` for the variable of id `i`.
        ///
        /// @param values The values, by the value of the id.
        explicit TestPoint(std::vector<double> values)
            : values_(std::move(values))
        {
        }

        /// The value of `variable`.
        ///
        /// @param variable The variable.
        /// @return Its value.
        /// @pre The point has a value for the id of `variable`.
        [[nodiscard]] double operator[](const Variable variable) const
        {
            const std::size_t index = variable.id().value();
            DCHECK(index < values_.size()) << "called `TestPoint::operator[]` with " << variable << ", past a point of "
                                           << values_.size() << " values";

            return values_[index];
        }

    private:
        /// The values, by the value of the id.
        std::vector<double> values_;
    };
} // namespace hylix::testing

#endif // HYLIX_TESTING_TEST_POINT_H_7092A9AC_040B_4403_B22D_624949B18819
