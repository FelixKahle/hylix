// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What a ray is, by its type: one class template over the handle, two aliases, owning and copyable, its walk a
// random-access, sized and borrowed view of its entries by id. What it holds is tested through solves, in
// `model/model_analysis_test.cc`: a ray is made by a model alone.

#include <array>
#include <concepts>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"

#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/ray.h"

namespace hylix
{
    namespace
    {

        // Whether a ray of the handle `H` can be named.
        template<typename H>
        concept RayOf = requires { typename Ray<H>; };

        static_assert(std::same_as<DualRay, Ray<ConstraintId>> && std::same_as<PrimalRay, Ray<Variable>>);
        static_assert(!std::same_as<DualRay, PrimalRay>);
        static_assert(!RayOf<BinaryVariable> && !RayOf<VariableId> && !RayOf<int>);
        static_assert(std::copyable<DualRay> && std::movable<PrimalRay>);
        static_assert(!std::is_default_constructible_v<DualRay> && !std::is_default_constructible_v<PrimalRay>);

        static_assert(std::ranges::random_access_range<RayEntries<ConstraintId>> &&
                      std::ranges::sized_range<RayEntries<ConstraintId>> &&
                      std::ranges::borrowed_range<RayEntries<ConstraintId>>);
        static_assert(std::ranges::random_access_range<RayEntries<Variable>> &&
                      std::ranges::sized_range<RayEntries<Variable>> &&
                      std::ranges::borrowed_range<RayEntries<Variable>>);
        static_assert(std::same_as<std::ranges::range_value_t<RayEntries<Variable>>, RayEntry<Variable>>);
        static_assert(std::same_as<decltype(std::declval<const DualRay&>().entries()), RayEntries<ConstraintId>>);
        static_assert(std::same_as<decltype(std::declval<const PrimalRay&>()[std::declval<Variable>()]), double>);
        static_assert(std::is_trivially_copyable_v<RayEntry<Variable>>);

        TEST(RayTest, AnEmptyWalkHasNoEntry)
        {
            const RayEntries<ConstraintId> entries;

            EXPECT_EQ(entries.size(), 0U);
            EXPECT_TRUE(entries.empty());
        }

        // The ids of three constraints live when a ray was made, 2 removed before it, and their values.
        constexpr std::array<ConstraintId, 3> kIds = {ConstraintId{0}, ConstraintId{1}, ConstraintId{3}};
        constexpr std::array<double, 3> kValues = {0.5, 0.0, -2.0};

        TEST(RayTest, AWalkReadsEachIdWithItsValue)
        {
            const RayEntries<ConstraintId> entries(kIds, kValues);

            ASSERT_EQ(entries.size(), 3U);
            EXPECT_EQ(entries[0].handle, ConstraintId{0});
            EXPECT_EQ(entries[2].handle, ConstraintId{3});
            EXPECT_EQ(entries[2].value, -2.0);
        }

#if HYLIX_ASSERTIONS_ON
        TEST(RayDeathTest, AWalkOfIdsAndValuesOfTwoLengthsDies)
        {
            const std::array<double, 2> two = {1.0, 2.0};

            EXPECT_DEATH(static_cast<void>(RayEntries<ConstraintId>(kIds, two)),
                         "called `RayEntries::RayEntries` with 3 ids and 2 values");
            EXPECT_DEATH(static_cast<void>(RayEntryReader<ConstraintId>(kIds, two)),
                         "called `RayEntryReader::RayEntryReader` with 3 ids and 2 values");
        }

        TEST(RayDeathTest, AReadPastTheLastElementDies)
        {
            const RayEntryReader<ConstraintId> reader(kIds, kValues);

            EXPECT_DEATH(static_cast<void>(reader.read(3)),
                         "called `RayEntryReader::read` at place 3, past the 3 elements");
        }
#endif

    } // namespace
} // namespace hylix
