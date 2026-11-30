// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <format>
#include <optional>
#include <sstream>
#include <type_traits>
#include <utility>
#include <variant>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/outcome.h"
#include "hylix/solve/solution.h"

namespace hylix
{
    namespace
    {

        static_assert(std::variant_size_v<Outcome> == 5);
        static_assert(std::is_same_v<std::variant_alternative_t<0, Outcome>, Optimal>);
        static_assert(std::is_same_v<decltype(Optimal::solution), Solution>);
        static_assert(std::is_same_v<decltype(Optimal::duals), std::optional<DualSolution>>);
        static_assert(std::is_same_v<decltype(Stopped::incumbent), std::optional<Solution>>);
        static_assert(std::is_empty_v<Infeasible> && std::is_empty_v<Unbounded> &&
                      std::is_empty_v<InfeasibleOrUnbounded>);
        static_assert(std::is_same_v<decltype(best_solution(std::declval<const Outcome&>())), std::optional<Solution>>);
        static_assert(std::is_same_v<decltype(optimal_of(std::declval<const Outcome&>())), std::optional<Optimal>>);
        static_assert(std::is_same_v<decltype(stopped_of(std::declval<const Outcome&>())), std::optional<Stopped>>);

        TEST(OutcomeTest, OnlyAnOptimalOutcomeIsOptimal)
        {
            EXPECT_FALSE(is_optimal(Outcome(Infeasible{})));
            EXPECT_FALSE(is_optimal(Outcome(Unbounded{})));
            EXPECT_FALSE(is_optimal(Outcome(InfeasibleOrUnbounded{})));
            EXPECT_FALSE(is_optimal(Outcome(Stopped{
                .reason = StopReason::kTimeLimit,
                .incumbent = std::nullopt,
            })));
        }

        TEST(OutcomeTest, AnOutcomeThatIsNoOptimumHasNoOptimal)
        {
            EXPECT_FALSE(optimal_of(Outcome(Infeasible{})).has_value());
            EXPECT_FALSE(optimal_of(Outcome(Unbounded{})).has_value());
            EXPECT_FALSE(optimal_of(Outcome(Stopped{
                                        .reason = StopReason::kTimeLimit,
                                        .incumbent = std::nullopt,
                                    }))
                             .has_value());
        }

        TEST(OutcomeTest, AStoppedOutcomeHandsItsStopAndNoOtherDoes)
        {
            const std::optional<Stopped> stopped = stopped_of(Outcome(Stopped{
                .reason = StopReason::kDeadline,
                .incumbent = std::nullopt,
            }));

            if (!stopped.has_value())
            {
                FAIL() << "`stopped` should be present";
            }
            EXPECT_EQ(stopped->reason, StopReason::kDeadline);
            EXPECT_FALSE(stopped->incumbent.has_value());
            EXPECT_FALSE(stopped_of(Outcome(Infeasible{})).has_value());
            EXPECT_FALSE(stopped_of(Outcome(InfeasibleOrUnbounded{})).has_value());
        }

        TEST(OutcomeTest, AnOutcomeWithNoPointHasNoBestSolution)
        {
            EXPECT_EQ(best_solution(Outcome(Infeasible{})), std::nullopt);
            EXPECT_EQ(best_solution(Outcome(InfeasibleOrUnbounded{})), std::nullopt);
            EXPECT_EQ(best_solution(Outcome(Stopped{
                          .reason = StopReason::kStopToken,
                          .incumbent = std::nullopt,
                      })),
                      std::nullopt);
        }

        static_assert(std::formattable<Infeasible, char> && std::formattable<Unbounded, char> &&
                      std::formattable<InfeasibleOrUnbounded, char> && std::formattable<Stopped, char> &&
                      std::formattable<Optimal, char> && std::formattable<Outcome, char>);

        TEST(OutcomeTest, AnOutcomeWithNoPointPrintsAsItsWordsThroughEachWay)
        {
            std::ostringstream stream;
            stream << Unbounded{} << "; " << Outcome(InfeasibleOrUnbounded{});

            EXPECT_EQ(absl::StrCat(Infeasible{}), "infeasible");
            EXPECT_EQ(absl::StrCat(Unbounded{}), "unbounded");
            EXPECT_EQ(absl::StrCat(InfeasibleOrUnbounded{}), "infeasible or unbounded");
            EXPECT_EQ(std::format("{}", Infeasible{}), "infeasible");
            EXPECT_EQ(std::format("{:>12}", Unbounded{}), "   unbounded");
            EXPECT_EQ(stream.str(), "unbounded; infeasible or unbounded");
        }

        TEST(OutcomeTest, AStoppedRunPrintsWithItsReasonThroughEachWay)
        {
            const Stopped stopped{
                .reason = StopReason::kTimeLimit,
                .incumbent = std::nullopt,
            };
            std::ostringstream stream;
            stream << stopped;

            EXPECT_EQ(absl::StrCat(stopped), "stopped: time limit");
            EXPECT_EQ(std::format("{}", stopped), "stopped: time limit");
            EXPECT_EQ(stream.str(), "stopped: time limit");
        }

        TEST(OutcomeTest, AnOutcomePrintsAsTheAlternativeItHoldsThroughEachWay)
        {
            const Outcome stopped = Stopped{
                .reason = StopReason::kDeadline,
                .incumbent = std::nullopt,
            };
            std::ostringstream stream;
            stream << stopped;

            EXPECT_EQ(absl::StrCat(Outcome(Infeasible{})), "infeasible");
            EXPECT_EQ(absl::StrCat(Outcome(Unbounded{})), "unbounded");
            EXPECT_EQ(absl::StrCat(stopped), "stopped: deadline");
            EXPECT_EQ(std::format("{}", Outcome(InfeasibleOrUnbounded{})), "infeasible or unbounded");
            EXPECT_EQ(std::format("[{:<11}]", Outcome(Infeasible{})), "[infeasible ]");
            EXPECT_EQ(stream.str(), "stopped: deadline");
        }

        TEST(StopReasonTest, AReasonPrintsAsItsWordsThroughEachWay)
        {
            std::ostringstream stream;
            stream << StopReason::kPollFunction;

            EXPECT_EQ(absl::StrCat(StopReason::kTimeLimit), "time limit");
            EXPECT_EQ(absl::StrCat(StopReason::kIterationLimit), "iteration limit");
            EXPECT_EQ(absl::StrCat(StopReason::kSearchLimit), "search limit");
            EXPECT_EQ(absl::StrCat(StopReason::kObjectiveBound), "objective bound");
            EXPECT_EQ(absl::StrCat(StopReason::kObjectiveTarget), "objective target");
            EXPECT_EQ(absl::StrCat(StopReason::kUnknown), "unknown");
            EXPECT_EQ(absl::StrCat(StopReason::kStopToken), "stop token");
            EXPECT_EQ(std::format("{}", StopReason::kDeadline), "deadline");
            EXPECT_EQ(stream.str(), "poll function");
        }

    } // namespace
} // namespace hylix
