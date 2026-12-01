// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's thread scheduler that the backend's fitting of a thread's scheduler rests on,
// each pinned by a test that calls HiGHS itself. The scheduler belongs to a thread, so each test runs on a
// thread of its own, which starts with none, and ends it before the thread ends. No test here uses the library,
// but for the backend's answer to whether the system lets a thread that ends join another.
//
// Each solve sets a time limit far above what its model needs, and a mixed-integer one a node limit too.

#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsCallback.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/simplex/SimplexConst.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/thread_end.h"
#include "hylix/testing/bounded_wait.h"
#include "hylix/testing/highs_hand_models.h"
#include "hylix/testing/highs_scheduler.h"
#include "hylix/testing/process_threads.h"

namespace hylix
{
    namespace
    {

        using testing::has_scheduler_of;
        using testing::make_highs_scheduler;
        using testing::process_thread_count;
        using testing::process_thread_count_falls_to;
        using testing::settled_process_thread_count;
        using testing::wait_until;

        // Makes `highs` hold maximise x + 2y within x + y <= 4, 0 <= x <= 3, 0 <= y <= 2.5: optimal at x = 1.5,
        // y = 2.5.
        void make_program(Highs& highs)
        {
            ASSERT_EQ(highs.addCol(1.0, 0.0, 3.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(2.0, 0.0, 2.5, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {1.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 4.0, 2, columns.data(), coefficients.data()), HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
        }

        // Makes `highs` hold a knapsack of six binaries: maximise the values 10, 13, 7, 8, 9, 4 within the weights
        // 5, 7, 4, 5, 6, 3 summing to at most 15. With presolve, cuts and heuristics off it is solved by a tree
        // search. The optimum is 27, of the items of weights 5, 7 and 3.
        void make_knapsack(Highs& highs)
        {
            const std::array<double, 6> values = {10.0, 13.0, 7.0, 8.0, 9.0, 4.0};
            const std::array<double, 6> weights = {5.0, 7.0, 4.0, 5.0, 6.0, 3.0};
            std::array<HighsInt, 6> columns{};
            for (std::size_t item = 0; item < values.size(); ++item)
            {
                ASSERT_EQ(highs.addCol(values[item], 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
                ASSERT_EQ(highs.changeColIntegrality(static_cast<HighsInt>(item), HighsVarType::kInteger),
                          HighsStatus::kOk);
                columns[item] = static_cast<HighsInt>(item);
            }
            ASSERT_EQ(highs.addRow(-kHighsInf, 15.0, 6, columns.data(), weights.data()), HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
        }

        // Runs `body` on a thread of its own, which starts with no scheduler, and waits for it to end.
        template<typename Body>
            requires(std::invocable<Body&>)
        void on_a_fresh_thread(Body body)
        {
            std::jthread thread(body);
            thread.join();
        }

        // Making a scheduler of `n` threads on a thread that has none makes one of exactly `n`, the calling
        // thread among them, and starts `n - 1` threads. HiGHS's own path, `initializeMultiThreading`, calls
        // `highs::parallel::initialize_scheduler` with the count of `threads`.
        TEST(HighsSchedulerBehaviourTest, AFreshThreadMakesASchedulerOfTheCountAsked)
        {
            on_a_fresh_thread([]
            {
                const std::size_t before = settled_process_thread_count();

                ASSERT_TRUE(make_highs_scheduler(3));

                EXPECT_TRUE(has_scheduler_of(3));
                EXPECT_GE(process_thread_count(), before + 2);
                Highs::resetThreadScheduler(true);
            });
        }

        // A second request on a thread that has a scheduler does nothing; the first size stays, and a request of
        // another count is an error.
        TEST(HighsSchedulerBehaviourTest, ASecondRequestKeepsTheSchedulerThereIs)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(2));

                EXPECT_FALSE(make_highs_scheduler(4));

                EXPECT_TRUE(has_scheduler_of(2));
                Highs::resetThreadScheduler(true);
            });
        }

        // With `threads` at 0 a solve takes the scheduler the thread has, whatever its size, and succeeds.
        TEST(HighsSchedulerBehaviourTest, ASolveWithThreadsAtZeroTakesTheSchedulerThereIs)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(2));
                Highs highs;
                ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 0));
                make_program(highs);

                EXPECT_EQ(highs.run(), HighsStatus::kOk);

                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_TRUE(has_scheduler_of(2));
                Highs::resetThreadScheduler(true);
            });
        }

        // With `threads` at another count than the scheduler's, the run fails and the model is not solved.
        TEST(HighsSchedulerBehaviourTest, ASolveWithThreadsAtAnotherCountFails)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(2));
                Highs highs;
                ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 3));
                make_program(highs);

                EXPECT_EQ(highs.run(), HighsStatus::kError);

                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kNotset);
                Highs::resetThreadScheduler(true);
            });
        }

        // With `threads` at the scheduler's own count, the run is accepted and takes that scheduler. This is the
        // run the backend starts after it has made the thread's scheduler fit the model's count.
        TEST(HighsSchedulerBehaviourTest, ASolveWithThreadsAtTheSchedulersCountIsAccepted)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(3));
                Highs highs;
                ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 3));
                make_program(highs);

                EXPECT_EQ(highs.run(), HighsStatus::kOk);

                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_TRUE(has_scheduler_of(3));
                Highs::resetThreadScheduler(true);
            });
        }

        // A solve on a thread with no scheduler makes one, of the count `threads` asks.
        TEST(HighsSchedulerBehaviourTest, ASolveOnAThreadWithNoSchedulerMakesOne)
        {
            on_a_fresh_thread([]
            {
                Highs highs;
                ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 2));
                make_program(highs);

                EXPECT_EQ(highs.run(), HighsStatus::kOk);

                EXPECT_TRUE(has_scheduler_of(2));
                Highs::resetThreadScheduler(true);
            });
        }

        // A blocking reset joins the scheduler's threads, so the process has as many as before it was made; a
        // scheduler of another size can be made after it.
        TEST(HighsSchedulerBehaviourTest, ABlockingResetJoinsTheThreadsAndLetsAnotherSizeBeMade)
        {
            on_a_fresh_thread([]
            {
                const std::size_t before = settled_process_thread_count();
                ASSERT_TRUE(make_highs_scheduler(4));
                EXPECT_GE(process_thread_count(), before + 3);

                Highs::resetThreadScheduler(true);

                EXPECT_TRUE(process_thread_count_falls_to(before));
                ASSERT_TRUE(make_highs_scheduler(2));
                EXPECT_TRUE(has_scheduler_of(2));
                EXPECT_GE(process_thread_count(), before + 1);
                Highs::resetThreadScheduler(true);
                EXPECT_TRUE(process_thread_count_falls_to(before));
            });
        }

        // After a blocking reset, a scheduler of another count is made through `initializeMultiThreading`, and a
        // run that asks for that count is accepted and solves on it. This is how the backend makes a thread's
        // scheduler fit a model whose count differs from the one the thread has.
        TEST(HighsSchedulerBehaviourTest, AfterABlockingResetARunOfAnotherCountIsAccepted)
        {
            on_a_fresh_thread([]
            {
                Highs first;
                ASSERT_TRUE(testing::make_quiet_and_bounded(first, 3));
                make_program(first);
                ASSERT_EQ(first.run(), HighsStatus::kOk);
                ASSERT_TRUE(has_scheduler_of(3));

                Highs::resetThreadScheduler(true);
                ASSERT_TRUE(make_highs_scheduler(2));
                Highs second;
                ASSERT_TRUE(testing::make_quiet_and_bounded(second, 2));
                make_program(second);

                EXPECT_EQ(second.run(), HighsStatus::kOk);

                EXPECT_EQ(second.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_TRUE(has_scheduler_of(2));
                Highs::resetThreadScheduler(true);
            });
        }

        // A reset where the thread has no scheduler does nothing.
        TEST(HighsSchedulerBehaviourTest, AResetWhereThereIsNoSchedulerDoesNothing)
        {
            on_a_fresh_thread([]
            {
                const std::size_t before = settled_process_thread_count();

                Highs::resetThreadScheduler(true);

                EXPECT_TRUE(process_thread_count_falls_to(before));
            });
        }

        // The threads each callback of a run was called on, by its type.
        struct CallbackThreads
        {
            std::mutex mutex;
            std::array<std::set<std::thread::id>, kNumCallbackType> threads;
        };

        // Makes `highs` record the thread of every call of its callback, for the logging and the four interrupt
        // types, and never asks it to stop.
        void record_callback_threads(Highs& highs, CallbackThreads& record)
        {
            ASSERT_EQ(highs.setCallback(
                          [&record](const int callback_type, const std::string& /*message*/,
                                    const HighsCallbackOutput* /*output*/, HighsCallbackInput* input, void* /*data*/)
            {
                const std::scoped_lock lock(record.mutex);
                record.threads[static_cast<std::size_t>(callback_type)].insert(std::this_thread::get_id());
                if (input != nullptr)
                {
                    input->user_interrupt = false;
                }
            }),
                      HighsStatus::kOk);
            for (const int callback_type :
                 {kCallbackLogging, kCallbackSimplexInterrupt, kCallbackIpmInterrupt, kCallbackMipInterrupt})
            {
                ASSERT_EQ(highs.startCallback(callback_type), HighsStatus::kOk);
            }
        }

        // On a scheduler of four threads, every callback of a tree search, of the simplex method run in
        // parallel and of the barrier method is called on the thread that called `run`, never on a worker. The
        // relaxations of a tree search do not ask the simplex interrupt at all.
        TEST(HighsSchedulerBehaviourTest, EveryCallbackRunsOnTheThreadThatCalledRun)
        {
            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(4));
                const std::set<std::thread::id> owner = {std::this_thread::get_id()};

                CallbackThreads tree;
                Highs knapsack;
                ASSERT_TRUE(testing::make_quiet_and_bounded(knapsack, 0));
                ASSERT_EQ(knapsack.setOptionValue("output_flag", true), HighsStatus::kOk);
                ASSERT_EQ(knapsack.setOptionValue("log_to_console", false), HighsStatus::kOk);
                make_knapsack(knapsack);
                record_callback_threads(knapsack, tree);
                EXPECT_EQ(knapsack.run(), HighsStatus::kOk);
                EXPECT_EQ(knapsack.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_EQ(tree.threads[kCallbackLogging], owner);
                EXPECT_EQ(tree.threads[kCallbackMipInterrupt], owner);
                EXPECT_TRUE(tree.threads[kCallbackSimplexInterrupt].empty());

                CallbackThreads simplex;
                Highs parallel;
                ASSERT_TRUE(testing::make_quiet_and_bounded(parallel, 0));
                make_program(parallel);
                ASSERT_EQ(parallel.setOptionValue("presolve", "off"), HighsStatus::kOk);
                ASSERT_EQ(parallel.setOptionValue("parallel", "on"), HighsStatus::kOk);
                ASSERT_EQ(parallel.setOptionValue("simplex_strategy", kSimplexStrategyDualMulti), HighsStatus::kOk);
                record_callback_threads(parallel, simplex);
                EXPECT_EQ(parallel.run(), HighsStatus::kOk);
                EXPECT_EQ(parallel.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_EQ(simplex.threads[kCallbackSimplexInterrupt], owner);

                CallbackThreads barrier;
                Highs interior;
                ASSERT_TRUE(testing::make_quiet_and_bounded(interior, 0));
                make_program(interior);
                ASSERT_EQ(interior.setOptionValue("presolve", "off"), HighsStatus::kOk);
                ASSERT_EQ(interior.setOptionValue("solver", "ipx"), HighsStatus::kOk);
                record_callback_threads(interior, barrier);
                EXPECT_EQ(interior.run(), HighsStatus::kOk);
                EXPECT_EQ(interior.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_EQ(barrier.threads[kCallbackIpmInterrupt], owner);

                Highs::resetThreadScheduler(true);
            });
        }

        // A scheduler of one thread starts no thread, and both a tree search and a simplex method asked to run
        // in parallel run on it to their optimum.
        TEST(HighsSchedulerBehaviourTest, ASchedulerOfOneThreadStartsNoneAndSolvesInParallelModes)
        {
            on_a_fresh_thread([]
            {
                const std::size_t before = settled_process_thread_count();
                ASSERT_TRUE(make_highs_scheduler(1));
                EXPECT_TRUE(process_thread_count_falls_to(before));

                Highs knapsack;
                ASSERT_TRUE(testing::make_quiet_and_bounded(knapsack, 0));
                make_knapsack(knapsack);
                EXPECT_EQ(knapsack.run(), HighsStatus::kOk);
                EXPECT_EQ(knapsack.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_EQ(knapsack.getInfo().objective_function_value, 27.0);

                Highs program;
                ASSERT_TRUE(testing::make_quiet_and_bounded(program, 0));
                make_program(program);
                ASSERT_EQ(program.setOptionValue("parallel", "on"), HighsStatus::kOk);
                ASSERT_EQ(program.setOptionValue("simplex_strategy", kSimplexStrategyDualMulti), HighsStatus::kOk);
                EXPECT_EQ(program.run(), HighsStatus::kOk);
                EXPECT_EQ(program.getModelStatus(), HighsModelStatus::kOptimal);

                EXPECT_TRUE(has_scheduler_of(1));
                EXPECT_TRUE(process_thread_count_falls_to(before));
                Highs::resetThreadScheduler(true);
            });
        }

        // A thread that solved and ends with no reset leaves its workers detached; a process that exits at once
        // after it ends cleanly, with no report of a sanitizer.
        TEST(HighsSchedulerBehaviourDeathTest, AProcessThatExitsRightAfterASolvingThreadEndedExitsCleanly)
        {
            GTEST_FLAG_SET(death_test_style, "threadsafe");

            EXPECT_EXIT(
                {
                    {
                        const std::jthread thread([]
                        {
                            Highs highs;
                            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 4));
                            make_knapsack(highs);
                            highs.run();
                        });
                    }
                    std::exit(0);
                },
                ::testing::ExitedWithCode(0), "");
        }

        // What the witness of a thread's end saw of the thread's scheduler: nothing yet, the scheduler of two threads
        // the thread made, or no scheduler.
        enum class Witnessed : int
        {
            kNothingYet,
            kTheScheduler,
            kNoScheduler,
        };

        // What the last witness saw. An atomic of an enum, so it has no destructor to run at the end of the process.
        std::atomic<Witnessed> witnessed{Witnessed::kNothingYet};

        // An object of thread storage that, when its thread ends, records whether HiGHS's handle of the thread still
        // holds the scheduler of two threads the thread made, and then ends it, blocking. Its shape is that of the
        // library's own object that ends a thread's scheduler (`thread_scheduler.cc`): made with nothing, and ended
        // by the thread.
        class SchedulerWitness
        {
        public:
            SchedulerWitness() = default;
            SchedulerWitness(const SchedulerWitness&) = delete;
            SchedulerWitness& operator=(const SchedulerWitness&) = delete;
            SchedulerWitness(SchedulerWitness&&) = delete;
            SchedulerWitness& operator=(SchedulerWitness&&) = delete;

            ~SchedulerWitness()
            {
                // Where HiGHS's handle had already let go, the question makes a scheduler of three, which the reset
                // below ends.
                witnessed = has_scheduler_of(2) ? Witnessed::kTheScheduler : Witnessed::kNoScheduler;
                Highs::resetThreadScheduler(true);
            }
        };

        // Makes the calling thread's witness, once: an object of thread storage local to a function, made the first
        // time the thread passes it.
        void witness_the_end_of_this_thread()
        {
            [[maybe_unused]] thread_local const SchedulerWitness kWitness;
        }

        // The order the library's ending of a thread's scheduler rests on. An object of thread storage made after
        // the thread's first request for a scheduler is destroyed while HiGHS's own per-thread handle still holds that
        // scheduler, so that a blocking reset from its destructor joins the workers. HiGHS's handle is an object of
        // thread storage whose making completes at the thread's first use of it, inside that request; the language
        // destroys objects of thread storage in the reverse of the order their making completed. On a system where a
        // thread that ends cannot join another, the witness's blocking end would never return, and the library joins
        // nothing there, resting on none of this: there it is skipped, asked of the backend's one answer per system.
        TEST(HighsSchedulerBehaviourTest, AnObjectOfThreadStorageMadeAfterTheSchedulerEndsBeforeHighsLetsGoOfIt)
        {
            if (!is_join_possible_at_thread_end())
            {
                GTEST_SKIP() << "no thread that ends can join another here, so no witness can end the scheduler";
            }
            witnessed = Witnessed::kNothingYet;
            const std::size_t before = settled_process_thread_count();

            on_a_fresh_thread([]
            {
                ASSERT_TRUE(make_highs_scheduler(2));
                witness_the_end_of_this_thread();
            });

            EXPECT_EQ(witnessed.load(), Witnessed::kTheScheduler);
            EXPECT_TRUE(process_thread_count_falls_to(before));
        }

        // Two threads, each with a scheduler of its own size, solve at once; each keeps its own count and
        // reaches its optimum. Each thread waits for the other's scheduler, and then for the other's count of the
        // process's threads, for at most two seconds each: so that neither solves, ends its scheduler or ends before
        // both have counted, and each count sees both threads and both schedulers' workers.
        TEST(HighsSchedulerBehaviourTest, TwoThreadsSolveAtOnceEachOnItsOwnScheduler)
        {
            const std::size_t before = settled_process_thread_count();
            std::atomic<int> made = 0;
            std::atomic<int> counted = 0;
            std::array<bool, 2> sized = {false, false};
            std::array<bool, 2> together = {false, false};
            std::array<bool, 2> counted_together = {false, false};
            std::array<HighsModelStatus, 2> statuses = {HighsModelStatus::kNotset, HighsModelStatus::kNotset};
            std::array<std::size_t, 2> threads_inside = {0, 0};
            const auto solve_on = [&](const std::size_t place, const std::size_t size)
            {
                const bool accepted = make_highs_scheduler(size);
                ++made;
                together[place] = wait_until([&made]
                {
                    return made.load() == 2;
                }, std::chrono::milliseconds(2000));
                threads_inside[place] = process_thread_count();
                ++counted;
                counted_together[place] = wait_until([&counted]
                {
                    return counted.load() == 2;
                }, std::chrono::milliseconds(2000));
                Highs highs;
                ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 0));
                make_knapsack(highs);
                highs.run();
                statuses[place] = highs.getModelStatus();
                sized[place] = accepted && has_scheduler_of(size);
                Highs::resetThreadScheduler(true);
            };
            {
                const std::jthread first(solve_on, 0, 2);
                const std::jthread second(solve_on, 1, 3);
            }

            EXPECT_TRUE(sized[0]);
            EXPECT_TRUE(sized[1]);
            EXPECT_EQ(statuses[0], HighsModelStatus::kOptimal);
            EXPECT_EQ(statuses[1], HighsModelStatus::kOptimal);
            ASSERT_TRUE(together[0] && together[1] && counted_together[0] && counted_together[1]);
            // The two threads of the test and the 1 + 2 workers of their schedulers, at least.
            EXPECT_GE(threads_inside[0], before + 2 + 3);
            EXPECT_GE(threads_inside[1], before + 2 + 3);
            EXPECT_TRUE(process_thread_count_falls_to(before));
        }

    } // namespace
} // namespace hylix
