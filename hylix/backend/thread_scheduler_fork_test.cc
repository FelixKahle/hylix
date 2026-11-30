// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// How the library's ending of a thread's scheduler behaves in a child process: a forked child of a thread that solved,
// which has the thread's storage and none of its workers, and a process that `std::exit`s from a handler, inside a
// run. Each child is forked by the test and given a bound: the test waits for it at most ten seconds, reading what it
// writes to its standard error meanwhile, and kills it past the bound, so that a child that hangs ends as a failed
// test. The build compiles this file on the systems that fork.
//
// Every model is bounded by a time limit of ten seconds and, for a tree search, ten thousand nodes.
//
// The calls and types of the system, `fork`, `kill`, `fcntl`, `pid_t` and `ssize_t` among them, are declared by the
// POSIX headers included here, each through headers of its own that differ from system to system; the lint that asks
// for the header that declares a name directly is told so where they are used.

#include <array>
#include <chrono>
#include <concepts>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

#include "gtest/gtest.h"

#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/stop_conditions.h"
#include "hylix/testing/bounded_wait.h"
#include "hylix/testing/hand_models.h"

namespace hylix
{
    namespace
    {

        // How a child forked by a test ended.
        struct ChildEnd
        {
            // Whether it ended within its bound; one that did not was killed.
            bool ended_in_bound = false;
            // Whether it exited with the code 0.
            bool exited_with_zero = false;
            // Whether it was ended by the signal of an abort.
            bool aborted = false;
            // What it wrote to its standard error.
            std::string error_text;
        };

        // Reads what is waiting in `descriptor`, which does not block, into `text`.
        void drain(const int descriptor, std::string& text)
        {
            std::array<char, 4096> buffer{};
            // Bounded: each pass reads at least one byte the child wrote, and the child writes a bounded amount
            // before it is killed.
            // NOLINTNEXTLINE(misc-include-cleaner): `ssize_t` comes through `unistd.h`.
            for (ssize_t read_count = read(descriptor, buffer.data(), buffer.size()); read_count > 0;
                 read_count = read(descriptor, buffer.data(), buffer.size()))
            {
                // Exact: positive, and at most the size of the buffer.
                text.append(buffer.data(), static_cast<std::size_t>(read_count));
            }
        }

        // Forks a child that runs `body` with its standard error written into a pipe, and exits with 0 where `body`
        // returns; waits for it at most ten seconds, reading the pipe meanwhile, and kills and reaps it past that.
        template<typename Body>
            requires(std::invocable<Body&>)
        ChildEnd run_in_a_bounded_child(Body body)
        {
            std::array<int, 2> pipe_ends{};
            ChildEnd end;
            if (pipe(pipe_ends.data()) != 0)
            {
                ADD_FAILURE() << "the system should make a pipe";
                return end;
            }
            const pid_t child = fork(); // NOLINT(misc-include-cleaner): `pid_t` comes through `unistd.h`.
            if (child == 0)
            {
                close(pipe_ends[0]);
                dup2(pipe_ends[1], STDERR_FILENO);
                body();
                std::exit(0);
            }
            close(pipe_ends[1]);
            if (child < 0)
            {
                close(pipe_ends[0]);
                ADD_FAILURE() << "the system should fork";
                return end;
            }
            fcntl(pipe_ends[0], F_SETFL, O_NONBLOCK); // NOLINT(misc-include-cleaner): declared through `fcntl.h`.

            int status = 0;
            end.ended_in_bound = testing::wait_until([&]
            {
                drain(pipe_ends[0], end.error_text);
                return waitpid(child, &status, WNOHANG) == child;
            }, std::chrono::milliseconds(10000));
            if (!end.ended_in_bound)
            {
                kill(child, SIGKILL); // NOLINT(misc-include-cleaner): declared through `csignal`.
                waitpid(child, &status, 0);
            }
            drain(pipe_ends[0], end.error_text);
            close(pipe_ends[0]);
            end.exited_with_zero = WIFEXITED(status) && WEXITSTATUS(status) == 0;
            end.aborted = WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
            return end;
        }

        // A forked child of a thread that solved, which leaves by `std::exit`, ends within its bound and makes no
        // join: the library's object knows it is in another process and does nothing, and HiGHS's own handle lets go
        // of the scheduler as it does without the library. On a system where detaching a thread the child does not
        // have fails, HiGHS's handle aborts there, as it does for a scheduler made without the library; the library
        // adds no join, which in such a child would wait for a thread that is not there.
        TEST(ThreadSchedulerForkTest, AForkedChildOfAThreadThatSolvedEndsWithNoJoin)
        {
            ChildEnd end;
            bool optimal = false;
            {
                const std::jthread solver([&end, &optimal]
                {
                    testing::BuiltModel built = testing::build(testing::knapsack().model);
                    const auto result = built.model.solve();
                    optimal = result.has_value() && is_optimal(result->outcome);
                    end = run_in_a_bounded_child([]
                    {
                    });
                });
            }

            EXPECT_TRUE(optimal);
            EXPECT_TRUE(end.ended_in_bound);
            EXPECT_EQ(end.error_text.find("join"), std::string::npos) << end.error_text;
            // Which thread call failed is said by one standard library (`thread::detach failed`) and not by the
            // other (`No such process`), so the abort is taken as it is: what the test holds of the library is the
            // bound, which a join of a thread the child does not have would pass on a system that waits for it.
            EXPECT_TRUE(end.exited_with_zero || end.aborted) << end.error_text;
        }

        // A process whose polled function calls `std::exit` inside a run ends within its bound and exits 0: the
        // solving thread's storage is destroyed under the running solve, and the library's object makes no blocking
        // reset there.
        TEST(ThreadSchedulerForkTest, AnExitFromAHandlerInsideARunEndsTheProcess)
        {
            const ChildEnd end = run_in_a_bounded_child([]
            {
                testing::BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model);
                built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
                built.model.set(RunSettings::kUseWarmStart, false);
                auto leave = [](const Progress& /*progress*/)
                {
                    std::exit(0);
                    return Poll::kContinue;
                };
                [[maybe_unused]] const auto result = built.model.solve(leave);
                // The run asked the function, which ended the process; reaching here is a failure.
                std::exit(2);
            });

            EXPECT_TRUE(end.ended_in_bound);
            EXPECT_TRUE(end.exited_with_zero) << end.error_text;
        }

    } // namespace
} // namespace hylix
