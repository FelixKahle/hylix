// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <cstdint>
#include <optional>

#include "gtest/gtest.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/grid_subscript.h"

namespace hylix
{
    namespace
    {

        // An argument of a subscript is an index of any standard integer type, `kAll` or a slice.
        static_assert(GridSubscript<int> && GridSubscript<std::size_t> && GridSubscript<std::int8_t>);
        static_assert(GridSubscript<All> && GridSubscript<Slice>);
        static_assert(!GridSubscript<bool> && !GridSubscript<char> && !GridSubscript<double>);
        static_assert(!GridSubscript<const All&>);

        // The dimensions kept are those whose argument is no index.
        static_assert(kKeptDimensions<int, int, int> == 0);
        static_assert(kKeptDimensions<int, All, std::size_t> == 1);
        static_assert(kKeptDimensions<All, Slice, std::int64_t> == 2);
        static_assert(kKeptDimensions<Slice> == 1);

        TEST(GridSubscriptTest, ACutKeepsADimensionOnlyWhereItSaysSo)
        {
            const DimensionCut fixed{
                .offset = 8,
                .kept = std::nullopt,
            };
            const DimensionCut kept{
                .offset = 0,
                .kept =
                    KeptDimension{
                        .extent = 3,
                        .stride = 4,
                    },
            };

            EXPECT_EQ(fixed.offset, std::size_t{8});
            EXPECT_FALSE(fixed.kept.has_value());
            ASSERT_TRUE(kept.kept.has_value());
            EXPECT_EQ(kept.kept.value_or(KeptDimension{}).extent, std::size_t{3});
            EXPECT_EQ(kept.kept.value_or(KeptDimension{}).stride, std::size_t{4});
        }

    } // namespace
} // namespace hylix
