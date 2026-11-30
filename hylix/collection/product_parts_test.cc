// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <forward_list>
#include <ranges>
#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/collection/product_parts.h"

namespace hylix
{
    namespace
    {

        using VectorView = std::ranges::ref_view<std::vector<int>>;
        using ListView = std::ranges::ref_view<std::forward_list<int>>;
        using Filtered = std::ranges::filter_view<VectorView, bool (*)(int)>;

        // Forward views walked while `const`, one or more.
        static_assert(ProductParts<VectorView> && ProductParts<VectorView, ListView>);
        static_assert(!ProductParts<> && !ProductParts<std::vector<int>> && !ProductParts<Filtered>);

        // Random-access where every part is random-access and sized.
        static_assert(kIsRandomAccessProduct<VectorView, std::ranges::iota_view<int, int>>);
        static_assert(!kIsRandomAccessProduct<VectorView, ListView>);

        // The ranges a product takes are those whose views are its parts.
        static_assert(ProductRanges<std::vector<int>&, const std::string&> && ProductRanges<std::vector<int>>);
        static_assert(!ProductRanges<> && !ProductRanges<int> && !ProductRanges<std::ranges::istream_view<int>>);

        TEST(ProductPartsTest, TheConceptsAreConstant)
        {
            EXPECT_TRUE((ProductParts<VectorView, ListView>));
        }

    } // namespace
} // namespace hylix
