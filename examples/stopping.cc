// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Stopping a run. The model is a small diet,
//
//     minimise    2 oats + 3 milk + apple
//     subject to  4 oats + 8 milk >= 16,   3 oats + 2 apple >= 6
//
// whose optimum is 7, at 2 oats and 1 milk. With presolve off and every run started cold, the dual simplex method
// solves it in a few iterations and asks before each whether to go on, which is where every condition below is checked.
// It is run eight times, and five of the runs stop:
//
// 1. under a time limit of 60 seconds, a setting of the model, read back as it prints: it ends optimal, at 7;
// 2. under a time limit of 0 seconds: it ends stopped by the time limit, as any run does that outlasts it;
// 3. with no time limit, `kNoLimit`, and a deadline that has passed: it ends stopped by the deadline before the solver
//    runs;
// 4. with no time limit, a deadline a minute away and a stop token nobody stops: it ends optimal;
// 5. under the time limit of 60 seconds again, with the token alone: it ends optimal;
// 6. with a polled function that allows the simplex method one iteration: it ends stopped by the function, before
//    any feasible point;
// 7. with a token, a deadline a minute away and a polled function, the token stopped from another thread while the run
//    goes on: it ends stopped by the token;
// 8. in whole servings, with 17 grams of protein asked, so that the continuous optimum, 7.375, is no whole diet, under
//    an objective target of 100 that any whole diet reaches: it ends stopped by the target, holding the first point
//    the search found. The best whole diet is 9, at 3 oats and 1 milk; the point the search stops with is a whole diet
//    of cost at most 100, which the program checks against the rows, and on one thread it is the same on every run.
//
// The last run needs the other thread to stop the token while the run is going on, and not before it starts or after
// it ends, or it would end otherwise on another day. So the polled function, at its first question, tells the other
// thread the run has started and waits until the token is stopped; the next question finds it stopped. Each wait is
// bounded, and the other thread is joined on every path.
//
// It shows `RunSettings::kTimeLimit` set and read, `solve(stop_token)`, `solve(poll)`, `solve(StopConditions{...})`
// with a token, a deadline and a polled function, `Deadline::in`, the `Progress` a polled function is shown,
// `RunSettings::kObjectiveTarget`, and the `Stopped` outcome with its reason and the point it holds,
// `Stopped::incumbent`.

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <expected>
#include <iostream>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string_view>
#include <thread>

#include "hylix/hylix.h"

namespace
{
    // The longest any wait between the two threads lasts; far longer than the run takes.
    constexpr std::chrono::seconds kLongestWait{30};

    bool is_near(const double value, const double expected)
    {
        return std::abs(value - expected) <= 1e-6 * (1.0 + std::abs(expected));
    }

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // Whether a run ended optimal at 7, and says how it ended.
    bool ended_optimal(const std::string_view run, const std::expected<hylix::SolveResult, hylix::SolveError>& result)
    {
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        if (!optimal.has_value())
        {
            std::cerr << "wrong answer: the " << run << " should end optimal\n";
            return false;
        }
        std::cout << run << ": optimal, " << optimal->solution.objective() << '\n';
        return expect(is_near(optimal->solution.objective(), 7.0), "the optimum should be 7");
    }

    // Whether a run ended stopped for `reason`, and says how it ended.
    bool ended_stopped(const std::string_view run, const std::expected<hylix::SolveResult, hylix::SolveError>& result,
                       const hylix::StopReason reason)
    {
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        const std::optional<hylix::Stopped> stopped = hylix::stopped_of(result->outcome);
        if (!stopped.has_value())
        {
            std::cerr << "wrong answer: the " << run << " should end stopped\n";
            return false;
        }
        std::cout << run << ": " << result->outcome << ", " << (stopped->incumbent.has_value() ? "with" : "without")
                  << " a feasible point\n";
        return expect(stopped->reason == reason, "the run should stop for the reason given");
    }
} // namespace

int main()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);
    // Every run starts cold: a run that starts from the optimum the last one left takes no iteration and asks nothing.
    model.set(hylix::RunSettings::kUseWarmStart, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});

    const hylix::Variable oats = model.add_variable("oats");
    const hylix::Variable milk = model.add_variable("milk");
    const hylix::Variable apple = model.add_variable("apple");
    const hylix::ConstraintId protein = model.add_constraint(4 * oats + 8 * milk >= 16, "protein");
    model.add_constraint(3 * oats + 2 * apple >= 6, "fibre");
    model.minimize(2 * oats + 3 * milk + apple);

    std::cout << "the time limit is " << model.get(hylix::RunSettings::kTimeLimit) << '\n';
    bool correct = ended_optimal("run under the time limit", model.solve());

    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{0});
    correct = ended_stopped("run under no time at all", model.solve(), hylix::StopReason::kTimeLimit) && correct;
    // The two runs with a deadline need no time limit: the deadline bounds them.
    model.set(hylix::RunSettings::kTimeLimit, hylix::kNoLimit);

    correct = ended_stopped("run past its deadline",
                            model.solve(hylix::StopConditions{
                                .deadline = hylix::Deadline::in(std::chrono::seconds{0}),
                            }),
                            hylix::StopReason::kDeadline) &&
        correct;

    const std::stop_source never_stopped;
    correct = ended_optimal("run with a deadline a minute away",
                            model.solve(hylix::StopConditions{
                                .token = never_stopped.get_token(),
                                .deadline = hylix::Deadline::in(std::chrono::seconds{60}),
                            })) &&
        correct;
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    correct = ended_optimal("run with a token nobody stops", model.solve(never_stopped.get_token())) && correct;

    std::optional<hylix::Phase> phase_at_stop;
    const auto one_iteration = [&phase_at_stop](const hylix::Progress& progress)
    {
        if (progress.simplex_iterations.value_or(0) < 1)
        {
            return hylix::Poll::kContinue;
        }
        phase_at_stop = progress.phase;
        return hylix::Poll::kStop;
    };
    correct =
        ended_stopped("run allowed one iteration", model.solve(one_iteration), hylix::StopReason::kPollFunction) &&
        correct;
    if (phase_at_stop.has_value())
    {
        std::cout << "  it stopped in the " << *phase_at_stop << " method\n";
    }

    std::stop_source stop_source;
    std::mutex mutex;
    std::condition_variable changed;
    bool run_started = false;
    const std::jthread stopper([&]
    {
        std::unique_lock lock(mutex);
        if (changed.wait_for(lock, kLongestWait, [&run_started]
        {
            return run_started;
        }))
        {
            stop_source.request_stop();
        }
        changed.notify_all();
    });
    const auto wait_for_stop = [&](const hylix::Progress& /*progress*/)
    {
        std::unique_lock lock(mutex);
        run_started = true;
        changed.notify_all();
        changed.wait_for(lock, kLongestWait, [&stop_source]
        {
            return stop_source.stop_requested();
        });
        return hylix::Poll::kContinue;
    };
    correct = ended_stopped("run stopped from another thread",
                            model.solve(hylix::StopConditions{
                                .token = stop_source.get_token(),
                                .deadline = hylix::Deadline::in(std::chrono::seconds{60}),
                                .poll = wait_for_stop,
                            }),
                            hylix::StopReason::kStopToken) &&
        correct;

    // Servings bought whole, 17 grams of protein, so that the continuous optimum is no whole diet, and a target any
    // whole diet reaches: the search ends at the first point it finds. On one thread it takes the same path everywhere.
    model.set_lower(protein, 17.0);
    model.set(hylix::RunSettings::kThreads, hylix::ThreadCount::one());
    model.set_type(oats, hylix::VariableType::kInteger);
    model.set_type(milk, hylix::VariableType::kInteger);
    model.set_type(apple, hylix::VariableType::kInteger);
    model.set(hylix::MipSettings::kNodeLimit, 10'000);
    model.set(hylix::RunSettings::kObjectiveTarget, 100.0);
    const std::expected<hylix::SolveResult, hylix::SolveError> targeted = model.solve();
    correct =
        ended_stopped("run in whole servings, to a target of 100", targeted, hylix::StopReason::kObjectiveTarget) &&
        correct;
    const std::optional<hylix::Stopped> at_target = targeted ? hylix::stopped_of(targeted->outcome) : std::nullopt;
    if (at_target.has_value() && at_target->incumbent.has_value())
    {
        const hylix::Solution& found = *at_target->incumbent;
        std::cout << "  it found a diet of cost " << found.objective() << ": " << std::llround(found[oats]) << " oats, "
                  << std::llround(found[milk]) << " milk, " << std::llround(found[apple]) << " apples\n";
        correct = expect(found.objective() <= 100.0 && 4 * found[oats] + 8 * found[milk] >= 17 - 1e-6 &&
                             3 * found[oats] + 2 * found[apple] >= 6 - 1e-6,
                         "the point it stops with should be a diet within the target") &&
            correct;
    }
    else
    {
        correct = expect(false, "a run stopped at its target should hold the point that reached it") && correct;
    }

    return correct ? 0 : 1;
}
