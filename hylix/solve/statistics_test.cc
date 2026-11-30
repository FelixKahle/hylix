// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <optional>
#include <type_traits>

#include "gtest/gtest.h"

#include "hylix/solve/limit.h"
#include "hylix/solve/statistics.h"

namespace hylix
{
    namespace
    {

        static_assert(std::is_aggregate_v<SolveStatistics> && std::is_aggregate_v<MipProgress>);
        static_assert(std::is_aggregate_v<MipStatistics>);
        static_assert(std::is_trivially_copyable_v<MipProgress>);

        TEST(SolveStatisticsTest, StatisticsMadeEmptyCountNothingAndHaveNoSearch)
        {
            const SolveStatistics statistics;

            EXPECT_EQ(statistics.run_time, Seconds{0.0});
            EXPECT_EQ(statistics.simplex_iterations, 0);
            EXPECT_EQ(statistics.barrier_iterations, 0);
            EXPECT_EQ(statistics.crossover_iterations, 0);
            EXPECT_EQ(statistics.first_order_iterations, 0);
            EXPECT_EQ(statistics.mip, std::nullopt);
        }

        TEST(SolveStatisticsTest, TwoStatisticsAreEqualWhereEveryMemberIs)
        {
            const SolveStatistics first{
                .run_time = Seconds{0.5},
                .simplex_iterations = 3,
                .mip =
                    MipStatistics{
                        .progress =
                            MipProgress{
                                .nodes = 1,
                                .dual_bound = 2.0,
                                .gap = 0.0,
                            },
                        .primal_dual_integral = 1.5,
                    },
            };
            SolveStatistics second = first;

            EXPECT_EQ(first, second);
            second.mip->progress.nodes = 2;
            EXPECT_NE(first, second);
        }

    } // namespace
} // namespace hylix
