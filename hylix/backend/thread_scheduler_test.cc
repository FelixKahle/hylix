// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The scheduler of a solving thread, as a model's count of threads makes it: each test solves through the library on
// a thread of its own, which starts with no scheduler, and reads the size of the scheduler HiGHS then holds from
// HiGHS's own answer, and the threads of the process from the system, held to one side only and with a bounded wait.
// Every wait of a test ends by its own bound, and every model is bounded by a time limit of ten seconds and, for a
// tree search, ten thousand nodes, far above what any needs.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/backend/thread_end.h"
#include "hylix/model/model.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/bounded_wait.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/highs_scheduler.h"
#include "hylix/testing/process_threads.h"

namespace hylix
{
    namespace
    {

        using testing::has_scheduler_of;
        using testing::make_highs_scheduler;
        using testing::process_thread_count_falls_to;
        using testing::process_thread_ids;
        using testing::settled_process_thread_count;
        using testing::wait_until;

        // Runs `body` on a thread of its own, which starts with no scheduler, and waits for it to end.
        template<typename Body>
            requires(std::invocable<Body&>)
        void on_a_fresh_thread(Body body)
        {
            std::jthread thread(std::move(body));
            thread.join();
        }

        // The hand-worked knapsack, a tree search, built through the library to solve on `threads`.
        testing::BuiltModel knapsack_on(const std::optional<ThreadCount> threads)
        {
            testing::BuiltModel built = testing::build(testing::knapsack().model);
            built.model.set(RunSettings::kThreads, threads);
            return built;
        }

        // Whether a solve of `model` on the calling thread reaches its optimum.
        bool solves_to_optimum(Model& model)
        {
            const auto result = model.solve();
            return result.has_value() && is_optimal(result->outcome);
        }

        // Whether a solve of the hand-worked knapsack on `threads`, on the calling thread, reaches its optimum.
        bool solves_knapsack_on(const std::optional<ThreadCount> threads)
        {
            testing::BuiltModel built = knapsack_on(threads);
            return solves_to_optimum(built.model);
        }

        TEST(ThreadSchedulerTest, AModelOfThreeThreadsSolvesOnASchedulerOfThree)
        {
            on_a_fresh_thread([]
            {
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(3)));

                EXPECT_TRUE(has_scheduler_of(3));
            });
        }

        // HiGHS's own choice, where the count is absent, is `ThreadCount::physical_cores()`: a model that leaves the
        // count solves on a scheduler of exactly that many threads. This guards the declaration of HiGHS's
        // `available_core_count` that `thread_count.cc` writes by hand.
        TEST(ThreadSchedulerTest, AModelThatLeavesTheCountSolvesOnHighsOwnChoiceThePhysicalCores)
        {
            on_a_fresh_thread([]
            {
                EXPECT_TRUE(solves_knapsack_on(std::nullopt));

                EXPECT_TRUE(has_scheduler_of(ThreadCount::physical_cores().count()));
            });
        }

        TEST(ThreadSchedulerTest, ModelsOfTwoCountsSolvedInTurnOnOneThreadEachFindTheirSize)
        {
            on_a_fresh_thread([]
            {
                testing::BuiltModel three = knapsack_on(ThreadCount::of(3));
                testing::BuiltModel two = knapsack_on(ThreadCount::of(2));

                EXPECT_TRUE(solves_to_optimum(three.model));
                EXPECT_TRUE(has_scheduler_of(3));
                EXPECT_TRUE(solves_to_optimum(two.model));
                EXPECT_TRUE(has_scheduler_of(2));
                EXPECT_TRUE(solves_to_optimum(three.model));
                EXPECT_TRUE(has_scheduler_of(3));
            });
        }

        // A model that leaves the count after one that set one runs on the scheduler that is there, as HiGHS untold
        // does: nothing is ended and made again, and the workers are the same threads.
        TEST(ThreadSchedulerTest, AModelWithNoCountAfterACountRunsOnTheSchedulerThere)
        {
            on_a_fresh_thread([]
            {
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(2)));
                const std::vector<std::uint64_t> after_count = process_thread_ids();

                EXPECT_TRUE(solves_knapsack_on(std::nullopt));

                EXPECT_TRUE(has_scheduler_of(2));
                EXPECT_TRUE(std::ranges::includes(process_thread_ids(), after_count));
            });
        }

        // The thread's word is a hint: a program that ends the scheduler and makes one of another size itself, between
        // two runs of one model, has its next run refused for the size, and the library fits again and runs once
        // more. So too where the run scales the model, which the library asks HiGHS about before the run.
        TEST(ThreadSchedulerTest, ARunRefusedForTheSchedulersSizeIsFittedAgainAndRunOnceMore)
        {
            on_a_fresh_thread([]
            {
                testing::BuiltModel built = knapsack_on(ThreadCount::of(2));
                ASSERT_TRUE(solves_to_optimum(built.model));
                testing::end_highs_scheduler();
                ASSERT_TRUE(make_highs_scheduler(3));

                EXPECT_TRUE(solves_to_optimum(built.model));

                EXPECT_TRUE(has_scheduler_of(2));
                built.model.set(RunSettings::kObjectiveScaleExponent, 1);
                testing::end_highs_scheduler();
                ASSERT_TRUE(make_highs_scheduler(3));

                EXPECT_TRUE(solves_to_optimum(built.model));

                EXPECT_TRUE(has_scheduler_of(2));
            });
        }

        // Two runs of one count on one thread keep its scheduler: every thread the first run left is still the
        // process's after the second. A scheduler ended and made again would have joined its workers and started
        // others, of other ids.
        TEST(ThreadSchedulerTest, TheSameCountTwiceKeepsTheWorkers)
        {
            on_a_fresh_thread([]
            {
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(3)));
                const std::vector<std::uint64_t> after_first = process_thread_ids();

                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(3)));
                const std::vector<std::uint64_t> after_second = process_thread_ids();

                EXPECT_TRUE(std::ranges::includes(after_second, after_first));
                EXPECT_TRUE(has_scheduler_of(3));
            });
        }

        // A scheduler HiGHS made on the thread before, as a program that calls HiGHS beside the library makes one, is
        // ended and made again, of the model's count.
        TEST(ThreadSchedulerTest, ASchedulerHighsMadeOnTheThreadIsMadeAgainOfTheModelsCount)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(4));

                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(2)));

                EXPECT_TRUE(has_scheduler_of(2));
            });
        }

        // What the last witness of the end of a thread saw of the thread's scheduler.
        enum class Witnessed : int
        {
            kNothingYet,
            kEnded,
            kLeft,
        };

        // What the last witness saw. An atomic of an enum, so it has no destructor to run at the end of the process.
        std::atomic<Witnessed> witnessed{Witnessed::kNothingYet};

        // An object of thread storage made after HiGHS's handle is in use on its thread and before the library's own
        // object that ends the scheduler: destroyed after the library's object and before HiGHS's handle. It records
        // whether the scheduler of two threads the thread solved on is still there, and ends what its question made.
        class LibraryWitness
        {
        public:
            LibraryWitness() = default;
            LibraryWitness(const LibraryWitness&) = delete;
            LibraryWitness& operator=(const LibraryWitness&) = delete;
            LibraryWitness(LibraryWitness&&) = delete;
            LibraryWitness& operator=(LibraryWitness&&) = delete;

            ~LibraryWitness()
            {
                // Where the scheduler was ended, the question makes one of three threads, which is ended in turn.
                witnessed = has_scheduler_of(2) ? Witnessed::kLeft : Witnessed::kEnded;
                testing::end_highs_scheduler();
            }
        };

        // Makes the calling thread's witness, once.
        void witness_the_end_of_this_thread()
        {
            [[maybe_unused]] thread_local const LibraryWitness kWitness;
        }

        // The library's own object ends the thread's scheduler, joining its workers, while HiGHS's handle still holds
        // it: a witness destroyed between the two finds it ended. Where the library's object did not join, HiGHS's
        // handle, destroyed after the witness, would detach the workers instead, and the witness would find the
        // scheduler still there. On a system where a thread that ends cannot join another, the library leaves the
        // scheduler to HiGHS's handle, and the witness's own blocking end would never return: there it is skipped.
        TEST(ThreadSchedulerTest, TheLibraryEndsTheSchedulerBeforeHighsLetsGoOfIt)
        {
            if (!is_join_possible_at_thread_end())
            {
                GTEST_SKIP() << "no thread that ends can join another here, so the library joins no worker";
            }
            witnessed = Witnessed::kNothingYet;

            on_a_fresh_thread([]
            {
                // Puts HiGHS's handle to use, ending nothing, so that it is destroyed after the witness.
                testing::end_highs_scheduler();
                witness_the_end_of_this_thread();
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(2)));
            });

            EXPECT_EQ(witnessed.load(), Witnessed::kEnded);
        }

        // This test and the next watch the count of the process's threads alone, which cannot tell a join from a
        // detach: detached workers that are told to finish also leave the count within the bounded wait. That the
        // library joins is held by `TheLibraryEndsTheSchedulerBeforeHighsLetsGoOfIt`.
        TEST(ThreadSchedulerTest, AThreadThatSolvedAndEndedLeavesNoWorker)
        {
            const std::size_t before = settled_process_thread_count();

            on_a_fresh_thread([]
            {
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(3)));
            });

            EXPECT_TRUE(process_thread_count_falls_to(before));
        }

        TEST(ThreadSchedulerTest, AThreadThatSolvedOnTwoCountsAndEndedLeavesNoWorker)
        {
            const std::size_t before = settled_process_thread_count();

            on_a_fresh_thread([]
            {
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(3)));
                EXPECT_TRUE(solves_knapsack_on(ThreadCount::of(2)));
            });

            EXPECT_TRUE(process_thread_count_falls_to(before));
        }

        TEST(ThreadSchedulerTest, AModelMovedToAnotherThreadSolvesOnThatThreadsScheduler)
        {
            testing::BuiltModel built = knapsack_on(ThreadCount::of(2));
            bool optimal = false;
            bool sized = false;

            on_a_fresh_thread([model = std::move(built.model), &optimal, &sized]() mutable
            {
                optimal = solves_to_optimum(model);
                sized = has_scheduler_of(2);
            });

            EXPECT_TRUE(optimal);
            EXPECT_TRUE(sized);
        }

        // Waits, for at most two seconds, until `made` counts four.
        bool all_four_made(const std::atomic<int>& made)
        {
            return wait_until([&made]
            {
                return made.load() == 4;
            }, std::chrono::milliseconds(2000));
        }

        // Four threads, each solving a model of one thread, start no thread beyond the four of the test. The count is
        // held as at most, with a bounded wait, not exactly: the system may start a thread of its own for the process
        // at any time, and a thread that ended may linger in its count for a moment.
        TEST(ThreadSchedulerTest, FourThreadsSolvingModelsOfOneThreadStartNoWorker)
        {
            const std::size_t before = settled_process_thread_count();
            std::atomic<int> made = 0;
            std::atomic<int> optimal = 0;
            std::array<bool, 4> at_most_four_more{};
            {
                std::array<std::jthread, 4> threads;
                for (std::size_t place = 0; place < threads.size(); ++place)
                {
                    threads[place] = std::jthread([&made, &optimal, &at_most_four_more, before, place]
                    {
                        testing::BuiltModel built = knapsack_on(ThreadCount::one());
                        optimal += solves_to_optimum(built.model) ? 1 : 0;
                        ++made;
                        EXPECT_TRUE(all_four_made(made));
                        at_most_four_more[place] = process_thread_count_falls_to(before + 4);
                    });
                }
            }

            EXPECT_EQ(optimal, 4);
            for (const bool held : at_most_four_more)
            {
                EXPECT_TRUE(held);
            }
        }

        // The main thread of a process solves, and the process exits at once: the scheduler is ended as the thread's
        // objects are, and nothing a sanitizer reports is left. This test and the next cannot tell a join from a
        // detach either; they hold that an exit after a solve is clean. The child process runs the test alone, on its
        // main thread, `threadsafe`.
        TEST(ThreadSchedulerDeathTest, AProcessWhoseMainThreadSolvedExitsCleanly)
        {
            GTEST_FLAG_SET(death_test_style, "threadsafe");

            EXPECT_EXIT(
                {
                    if (!solves_knapsack_on(ThreadCount::of(3)))
                    {
                        std::exit(1);
                    }
                    std::exit(0);
                },
                ::testing::ExitedWithCode(0), "");
        }

        // A thread solves and ends, and the process exits at once after it.
        TEST(ThreadSchedulerDeathTest, AProcessThatExitsRightAfterASolvingThreadEndedExitsCleanly)
        {
            GTEST_FLAG_SET(death_test_style, "threadsafe");

            EXPECT_EXIT(
                {
                    std::atomic<bool> optimal = false;
                    {
                        const std::jthread thread([&optimal]
                        {
                            optimal = solves_knapsack_on(ThreadCount::of(3));
                        });
                    }
                    std::exit(optimal ? 0 : 1);
                },
                ::testing::ExitedWithCode(0), "");
        }

    } // namespace
} // namespace hylix
