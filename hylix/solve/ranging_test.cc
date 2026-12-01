// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What a ranging is, by its type: an owning value of plain records by id, its two walks random-access, sized and
// borrowed views. What it holds is tested through solves, in `model/model_analysis_test.cc`: a ranging is made by a
// model alone.

#include <array>
#include <concepts>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>

#include "gtest/gtest.h"

#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/ranging.h"

namespace hylix
{
    namespace
    {

        static_assert(std::copyable<Ranging> && !std::is_default_constructible_v<Ranging>);
        static_assert(std::same_as<BasisElement, std::variant<VariableId, ConstraintId>>);
        static_assert(std::same_as<decltype(RangingEnd::entering), std::optional<BasisElement>>);
        static_assert(std::same_as<decltype(RangingInterval::up), std::optional<RangingEnd>>);
        static_assert(std::same_as<decltype(VariableRanging::cost), RangingInterval> &&
                      std::same_as<decltype(VariableRanging::bound), RangingInterval>);
        static_assert(std::same_as<decltype(ConstraintRanging::bound), RangingInterval>);
        static_assert(std::same_as<RangingOf<Variable>, VariableRanging> &&
                      std::same_as<RangingOf<ConstraintId>, ConstraintRanging>);
        static_assert(
            std::same_as<decltype(std::declval<const Ranging&>()[std::declval<Variable>()]), const VariableRanging&>);
        static_assert(std::same_as<decltype(std::declval<const Ranging&>()[std::declval<ConstraintId>()]),
                                   const ConstraintRanging&>);
        static_assert(std::ranges::random_access_range<RangingEntries<Variable>> &&
                      std::ranges::sized_range<RangingEntries<Variable>> &&
                      std::ranges::borrowed_range<RangingEntries<Variable>>);
        static_assert(std::ranges::random_access_range<RangingEntries<ConstraintId>> &&
                      std::ranges::sized_range<RangingEntries<ConstraintId>> &&
                      std::ranges::borrowed_range<RangingEntries<ConstraintId>>);
        static_assert(
            std::same_as<decltype(std::declval<const Ranging&>().variables()), RangingEntries<Variable>> &&
            std::same_as<decltype(std::declval<const Ranging&>().constraints()), RangingEntries<ConstraintId>>);
        static_assert(
            std::same_as<std::ranges::range_value_t<RangingEntries<ConstraintId>>, RangingEntry<ConstraintId>>);

        TEST(RangingTest, AnEndAndAnIntervalArePlainData)
        {
            const RangingInterval interval{
                .down =
                    RangingEnd{
                        .value = 2.0,
                        .objective = 6.0,
                        .entering = BasisElement{ConstraintId{1}},
                        .leaving = BasisElement{VariableId{0}},
                    },
                .up = std::nullopt,
            };

            ASSERT_TRUE(interval.down.has_value());
            EXPECT_EQ(interval.down->entering, std::optional<BasisElement>(ConstraintId{1}));
            EXPECT_EQ(interval.down->leaving, std::optional<BasisElement>(VariableId{0}));
            EXPECT_FALSE(interval.up.has_value());
        }

        TEST(RangingTest, AnEmptyWalkHasNoEntry)
        {
            const RangingEntries<Variable> entries;

            EXPECT_EQ(entries.size(), 0U);
        }

#if HYLIX_ASSERTIONS_ON
        TEST(RangingDeathTest, AWalkOfIdsAndRecordsOfTwoLengthsOrAReadPastTheLastDies)
        {
            const std::array<ConstraintId, 2> ids = {ConstraintId{0}, ConstraintId{2}};
            const std::array<ConstraintRanging, 1> records = {ConstraintRanging{
                .bound = RangingInterval{.down = std::nullopt, .up = std::nullopt},
            }};
            const RangingEntryReader<ConstraintId> reader(std::span<const ConstraintId>(ids).first(1), records);

            EXPECT_DEATH(static_cast<void>(RangingEntries<ConstraintId>(ids, records)),
                         "called `RangingEntries::RangingEntries` with 2 ids and 1 records");
            EXPECT_DEATH(static_cast<void>(RangingEntryReader<ConstraintId>(ids, records)),
                         "called `RangingEntryReader::RangingEntryReader` with 2 ids and 1 records");
            EXPECT_DEATH(static_cast<void>(reader.read(1)),
                         "called `RangingEntryReader::read` at place 1, past the 1 elements");
        }
#endif

    } // namespace
} // namespace hylix
