// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <string>

#include "gtest/gtest.h"

#include "hylix/constraint/comparison.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/projections.h"
#include "hylix/model/variable_spec.h"

namespace hylix
{
    namespace
    {

        // A projection of one index to a constraint.
        struct OfOneIndex
        {
            [[nodiscard]] LinearConstraint<Variable> operator()(const std::size_t index) const
            {
                return Variable(VariableId{0}) <= static_cast<double>(index);
            }
        };

        // A projection of two indices to a constraint.
        struct OfTwoIndices
        {
            [[nodiscard]] LinearConstraint<Variable> operator()(const std::size_t first, const std::size_t second) const
            {
                return Variable(VariableId{0}) >= static_cast<double>(first + second);
            }
        };

        // A projection of one index to something that is no constraint.
        struct NotAConstraint
        {
            [[nodiscard]] std::size_t operator()(const std::size_t index) const
            {
                return index;
            }
        };

        // A projection of a key to a spec.
        struct SpecOfKey
        {
            [[nodiscard]] VariableSpec operator()(const std::string& key) const
            {
                return VariableSpec{.objective = static_cast<double>(key.size())};
            }
        };

        static_assert(IndicesProjection<OfOneIndex, 1>);
        static_assert(!IndicesProjection<OfOneIndex, 2>);
        static_assert(IndicesProjection<OfTwoIndices, 2>);
        static_assert(!IndicesProjection<OfTwoIndices, 1>);
        static_assert(!IndicesProjection<NotAConstraint, 1>);

        static_assert(ElementProjection<OfOneIndex, int>);
        static_assert(!ElementProjection<OfOneIndex, std::string>);
        static_assert(!ElementProjection<NotAConstraint, std::size_t>);

        static_assert(SpecProjection<SpecOfKey, std::string>);
        static_assert(!SpecProjection<SpecOfKey, int>);
        static_assert(!SpecProjection<OfOneIndex, std::size_t>);
        static_assert(!SpecProjection<VariableSpec, std::string>);

        TEST(ProjectionsTest, TheConceptsAreHeldAtCompileTime)
        {
            SUCCEED();
        }

    } // namespace
} // namespace hylix
