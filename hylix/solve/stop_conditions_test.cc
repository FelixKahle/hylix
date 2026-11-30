// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <chrono>
#include <concepts>
#include <format>
#include <limits>
#include <optional>
#include <sstream>
#include <stop_token>
#include <type_traits>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/stop_conditions.h"
#include "hylix/testing/counting_new.h"

namespace hylix
{
    namespace
    {

        // A function that answers whether to go on, as `PollFunction` asks.
        struct Patient
        {
            Poll operator()(const Progress& /*progress*/) const
            {
                return Poll::kContinue;
            }
        };

        // A function that answers with a `bool`, which `PollFunction` refuses.
        struct AnswersWithABool
        {
            bool operator()(const Progress& /*progress*/) const
            {
                return true;
            }
        };

        // A function that takes no progress.
        struct TakesNothing
        {
            Poll operator()() const
            {
                return Poll::kStop;
            }
        };

        static_assert(PollFunction<Patient> && PollFunction<Patient&> && PollFunction<const Patient&>);
        static_assert(PollFunction<Poll (*)(const Progress&)>);
        static_assert(!PollFunction<AnswersWithABool>);
        static_assert(!PollFunction<TakesNothing>);
        static_assert(!PollFunction<int>);

        static_assert(std::is_trivially_copyable_v<Deadline>);
        static_assert(std::is_aggregate_v<StopConditions> && std::is_aggregate_v<Progress>);
        // The conditions own their polled function, so they are moved and not copied.
        static_assert(std::movable<StopConditions> && !std::copyable<StopConditions>);

        TEST(StopConditionsTest, NothingIsGivenUnlessSet)
        {
            const StopConditions conditions;

            EXPECT_FALSE(conditions.token.stop_possible());
            EXPECT_EQ(conditions.deadline, std::nullopt);
            EXPECT_TRUE(conditions.poll == nullptr);
        }

        // Every member has its default, so the conditions are written with the members that are meant.
        TEST(StopConditionsTest, OneMemberIsTheWholeOfIt)
        {
            const StopConditions by_deadline{.deadline = Deadline::in(Seconds{5.0})};
            const StopConditions by_function{.poll = Patient{}};

            EXPECT_TRUE(by_deadline.deadline.has_value());
            EXPECT_TRUE(by_deadline.poll == nullptr);
            EXPECT_FALSE(by_function.token.stop_possible());
            EXPECT_EQ(by_function.poll(Progress{}), Poll::kContinue);
        }

        // The function is held, not viewed: one made in the statement that makes the conditions is called after it.
        TEST(StopConditionsTest, AFunctionMadeWithTheConditionsLivesWithThem)
        {
            const StopConditions conditions{
                .poll =
                    [answers = std::vector<Poll>{Poll::kStop, Poll::kContinue}](const Progress& /*progress*/)
            {
                return answers.front();
            },
            };

            EXPECT_EQ(conditions.poll(Progress{}), Poll::kStop);
        }

        // What `Model::solve(poll)` hands on borrows the function for the call, and allocates nothing.
        TEST(StopConditionsTest, ConditionsThatBorrowAFunctionAllocateNothingAndCallIt)
        {
            int calls = 0;
            auto counting = [&calls](const Progress& /*progress*/) mutable
            {
                ++calls;
                return calls < 2 ? Poll::kContinue : Poll::kStop;
            };

            const testing::Allocations before = testing::allocations_on_this_thread();
            const StopConditions conditions = borrowing_poll(counting);
            const testing::Allocations after = testing::allocations_on_this_thread();

            EXPECT_EQ(after - before, testing::Allocations{});
            EXPECT_EQ(conditions.poll(Progress{}), Poll::kContinue);
            EXPECT_EQ(conditions.poll(Progress{}), Poll::kStop);
            EXPECT_EQ(calls, 2);
        }

        TEST(StopConditionsTest, EachMemberIsGivenByName)
        {
            const std::stop_source source;
            const Patient patient;
            const StopConditions conditions{
                .token = source.get_token(),
                .deadline = Deadline::in(Seconds{30.0}),
                .poll = patient,
            };

            EXPECT_TRUE(conditions.token.stop_possible());
            EXPECT_TRUE(conditions.deadline.has_value());
            ASSERT_TRUE(conditions.poll != nullptr);
            EXPECT_EQ(conditions.poll(Progress{}), Poll::kContinue);
        }

        TEST(DeadlineTest, ADeadlineInADurationIsMeasuredFromItsMaking)
        {
            const std::chrono::steady_clock::time_point before = std::chrono::steady_clock::now();
            const Deadline deadline = Deadline::in(Seconds{60.0});
            const std::chrono::steady_clock::time_point after = std::chrono::steady_clock::now();

            EXPECT_GE(deadline.time(), before + std::chrono::seconds(60));
            EXPECT_LE(deadline.time(), after + std::chrono::seconds(60));
        }

        TEST(DeadlineTest, ADeadlineAtATimeIsThatTime)
        {
            const std::chrono::steady_clock::time_point time =
                std::chrono::steady_clock::now() + std::chrono::milliseconds(5);

            EXPECT_EQ(Deadline::at(time).time(), time);
        }

        TEST(DeadlineTest, ADeadlineHasPassedOnceTheClockIsPastIt)
        {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            const Deadline deadline = Deadline::at(now);

            EXPECT_FALSE(deadline.has_passed(now - std::chrono::seconds(1)));
            EXPECT_TRUE(deadline.has_passed(now));
            EXPECT_TRUE(deadline.has_passed(now + std::chrono::seconds(1)));
        }

        // A length too long for the clock is the latest time the clock can tell, an infinite one included, and one
        // too far back the earliest.
        TEST(DeadlineTest, ADeadlineBeyondTheClockIsTheClocksEnd)
        {
            constexpr double kInfinity = std::numeric_limits<double>::infinity();
            using Clock = std::chrono::steady_clock;

            EXPECT_EQ(Deadline::in(Seconds{kInfinity}).time(), Clock::time_point::max());
            EXPECT_EQ(Deadline::in(Seconds{1e300}).time(), Clock::time_point::max());
            EXPECT_EQ(Deadline::in(Seconds{-kInfinity}).time(), Clock::time_point::min());
            EXPECT_EQ(Deadline::in(Seconds{-1e300}).time(), Clock::time_point::min());
        }

        TEST(DeadlineTest, ADeadlineOfTheLatestTimeHasNotPassedAndOneOfTheEarliestHas)
        {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

            EXPECT_FALSE(Deadline::in(Seconds{std::numeric_limits<double>::infinity()}).has_passed(now));
            EXPECT_TRUE(Deadline::in(Seconds{-std::numeric_limits<double>::infinity()}).has_passed(now));
        }

#if HYLIX_ASSERTIONS_ON
        TEST(DeadlineDeathTest, ADeadlineInNanSecondsEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Deadline::in(Seconds{std::numeric_limits<double>::quiet_NaN()})),
                         "called `Deadline::in` with nan seconds");
        }
#endif

        TEST(PollTest, AnAnswerPrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << Poll::kStop;

            EXPECT_EQ(absl::StrCat(Poll::kContinue), "continue");
            EXPECT_EQ(std::format("{}", Poll::kStop), "stop");
            EXPECT_EQ(stream.str(), "stop");
        }

        TEST(PhaseTest, APhasePrintsAsItsWordsThroughEachWay)
        {
            std::ostringstream stream;
            stream << Phase::kBarrier;

            EXPECT_EQ(absl::StrCat(Phase::kSimplex), "simplex");
            EXPECT_EQ(absl::StrCat(Phase::kTreeSearch), "tree search");
            EXPECT_EQ(std::format("{}", Phase::kQuadratic), "quadratic");
            EXPECT_EQ(stream.str(), "barrier");
        }

        TEST(ProgressTest, AProgressMadeEmptyKnowsNothing)
        {
            const Progress progress;

            EXPECT_EQ(progress.elapsed, Seconds{0.0});
            EXPECT_EQ(progress.simplex_iterations, std::nullopt);
            EXPECT_EQ(progress.barrier_iterations, std::nullopt);
            EXPECT_EQ(progress.quadratic_iterations, std::nullopt);
            EXPECT_EQ(progress.objective, std::nullopt);
            EXPECT_FALSE(progress.mip.has_value());
        }

    } // namespace
} // namespace hylix
