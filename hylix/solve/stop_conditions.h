// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What may end one solve early, beside the model's limits: `StopConditions`, a point in time, `Deadline`, the
/// answer of a polled function, `Poll`, what it is told, `Progress` and its `Phase`, the concept of such a function,
/// `PollFunction`, and the conditions that borrow one for a call, `borrowing_poll`.
///
/// A limit is a setting of the model and lives on it; a condition is an argument of one solve and lives for that
/// call alone. The library checks the conditions each time HiGHS asks whether to go on, in the order of the members
/// of `StopConditions`, cheapest first: a stop token, a deadline, a polled function. A phase and an answer print as
/// their words through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `statistics.h`, `limit.h`, `number.h`, `printing.h` and `attributes.h` of the library, and Abseil's
/// checks, printing and `AnyInvocable`. The model uses it.

#ifndef HYLIX_SOLVE_STOP_CONDITIONS_H_103A2D6F_5A5C_4527_BEF1_6641F09AFF35
#define HYLIX_SOLVE_STOP_CONDITIONS_H_103A2D6F_5A5C_4527_BEF1_6641F09AFF35

#include <chrono>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <format>
#include <optional>
#include <ostream>
#include <stop_token>
#include <string>
#include <type_traits>

#include "absl/functional/any_invocable.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/statistics.h"

namespace hylix
{
    /// What a polled function answers when HiGHS asks whether to go on: not a `bool`, so that no reader takes
    /// "go on?" for "stop?". It prints as its word.
    enum class Poll
    {
        /// The run goes on: `continue`.
        kContinue,
        /// The run ends, `Stopped` with `StopReason::kPollFunction`: `stop`.
        kStop,
    };

    /// What is running when HiGHS asks whether to go on. It prints as its words.
    enum class Phase
    {
        /// The simplex method, of a continuous model or of the crossover after the barrier method: `simplex`.
        kSimplex,
        /// The barrier method, its linear algebra and its crossover's basis included: `barrier`.
        kBarrier,
        /// The tree search of a mixed-integer model: `tree search`.
        kTreeSearch,
        /// The method of a quadratic objective: `quadratic`.
        kQuadratic,
    };

    /// What a polled function is told: what HiGHS knows at the moment it asks, which depends on what is running.
    /// Plain data; every member but the phase and the time is absent where HiGHS did not say, never zero for it.
    ///
    /// It grows by members: a function that takes a `const Progress&` keeps compiling when a later HiGHS tells more.
    struct Progress
    {
        /// What is running.
        Phase phase = Phase::kSimplex;
        /// The time since the solve was called, by the steady clock, read once per question.
        Seconds elapsed{0.0};
        /// The iterations of the simplex method so far; present in the simplex method alone.
        std::optional<std::int64_t> simplex_iterations;
        /// The iterations of the barrier method so far; present in its main loop alone, absent while its linear
        /// algebra, its basis or its crossover asks.
        std::optional<std::int64_t> barrier_iterations;
        /// The iterations of the method of a quadratic objective so far; present in that method alone.
        std::optional<std::int64_t> quadratic_iterations;
        /// The objective of the best feasible point the tree search holds, or of the point the method of a quadratic
        /// objective is at; absent elsewhere, and in a tree search that holds no feasible point.
        std::optional<double> objective;
        /// The LP iterations of the tree search's relaxations so far; present in the tree search alone.
        std::optional<std::int64_t> lp_iterations;
        /// How far the tree search has come; present in the tree search alone.
        std::optional<MipProgress> mip;
    };

    /// A function a solve polls for whether to go on: called with a `const Progress&`, it answers a `Poll`.
    ///
    /// @tparam F The type of the function, as it is passed.
    template<typename F>
    concept PollFunction =
        std::invocable<F&, const Progress&> && std::same_as<std::invoke_result_t<F&, const Progress&>, Poll>;

    /// A point on the steady clock by which a solve must end: "answer by then". It is no setting: it ends one solve,
    /// and leaves nothing changed behind it. Trivially copyable.
    class Deadline
    {
    public:
        /// The deadline at `time`.
        ///
        /// @param time The point on the steady clock.
        /// @return The deadline.
        [[nodiscard]] static constexpr Deadline at(const std::chrono::steady_clock::time_point time)
        {
            return Deadline(time);
        }

        /// The deadline `duration` after now: measured from the making of the deadline, not from the call of
        /// `solve`, so that one deadline can bound several solves. One reading of the steady clock. Total over every
        /// length but NaN: a length that takes the clock past the latest time it can tell, an infinite one included,
        /// is that latest time, which never passes; one that takes it before the earliest is the earliest, which has
        /// passed.
        ///
        /// @param duration How long from now; negative for a time already gone.
        /// @return The deadline.
        /// @pre `duration` is not NaN.
        [[nodiscard]] static Deadline in(const Seconds duration)
        {
            DCHECK(!std::isnan(duration.count())) << "called `Deadline::in` with " << duration.count() << " seconds";

            return Deadline(after(std::chrono::steady_clock::now(), duration));
        }

        /// The point on the steady clock.
        ///
        /// @return The time of the deadline.
        [[nodiscard]] constexpr std::chrono::steady_clock::time_point time() const
        {
            return time_;
        }

        /// Whether the deadline has passed at `now`: `now` is at it or after it.
        ///
        /// @param now A reading of the steady clock.
        /// @return `true` where `now` is not before the deadline.
        [[nodiscard]] constexpr bool has_passed(const std::chrono::steady_clock::time_point now) const
        {
            return now >= time_;
        }

        /// Whether two deadlines are one point in time.
        [[nodiscard]] friend constexpr bool operator==(Deadline, Deadline) = default;

    private:
        /// The deadline at `time`.
        ///
        /// @param time The point on the steady clock.
        constexpr explicit Deadline(const std::chrono::steady_clock::time_point time)
            : time_(time)
        {
        }

        /// The point `duration` after `now`, held within the range of the steady clock.
        ///
        /// @param now A reading of the steady clock.
        /// @param duration A length that is not NaN.
        /// @return `now` and `duration`, or the latest or the earliest time of the clock where the sum lies beyond it.
        [[nodiscard]] static std::chrono::steady_clock::time_point
        after(const std::chrono::steady_clock::time_point now, const Seconds duration)
        {
            using Clock = std::chrono::steady_clock;
            // In seconds of a `double`, where the sum cannot overflow as the clock's integers would. A second of
            // margin at each end is far more than a `double` rounds by at the clock's range, about two microseconds,
            // so that the conversion below is exact enough to stay within it.
            const Seconds since_epoch = now.time_since_epoch();
            const Seconds latest = Seconds(Clock::time_point::max().time_since_epoch()) - Seconds{1.0};
            const Seconds earliest = Seconds(Clock::time_point::min().time_since_epoch()) + Seconds{1.0};
            if (since_epoch + duration >= latest)
            {
                return Clock::time_point::max();
            }
            if (since_epoch + duration <= earliest)
            {
                return Clock::time_point::min();
            }
            return now + std::chrono::duration_cast<Clock::duration>(duration);
        }

        /// The point on the steady clock.
        std::chrono::steady_clock::time_point time_;
    };

    /// The conditions that end one solve early, any of them together. Plain data, for designated initialisers:
    /// every member has its default, absent, and a member that is absent is not checked, so the conditions are
    /// written with the members that are meant, `StopConditions{.deadline = Deadline::in(Seconds{5})}`. Movable and
    /// not copyable: they own their polled function.
    ///
    /// They are checked each time HiGHS asks whether to go on, in the order of the members, cheapest first; the
    /// first that holds ends the run and is the reason reported, so the polled function is not called once the token
    /// or the deadline has spoken. A token already stopped or a deadline already passed ends the solve before HiGHS
    /// runs. HiGHS's first-order methods, `Method::kFirstOrder` and `Method::kFirstOrderHiPdlp`, never ask, so no
    /// condition ends them once they run; a time limit does.
    struct StopConditions
    {
        /// Ends the run once its source is asked to stop, from any thread: `StopReason::kStopToken`. A token made
        /// with no source can never be stopped, which is what absent means for it.
        std::stop_token token = {};
        /// Ends the run once the steady clock has passed it: `StopReason::kDeadline`.
        std::optional<Deadline> deadline = std::nullopt;
        /// Ends the run once it answers `Poll::kStop`: `StopReason::kPollFunction`; empty, `nullptr`, for none. Held,
        /// not viewed: the conditions own a copy of the function given, or the function moved in, so conditions
        /// named and kept never call a function that has ended. Called while `const`, so a function that counts
        /// counts in what it refers to; `std::ref(function)` hands one over that the caller keeps and reads. A small
        /// function, up to the size of two pointers, is held with no allocation; a larger one allocates once. It runs
        /// on a thread of the run, inside the solver's loop, never two calls at once, so it must be cheap; it is
        /// handed no model.
        absl::AnyInvocable<Poll(const Progress&) const> poll = nullptr;
    };

    /// The conditions of one solve that polls `poll` and nothing else, borrowing it for the call: what
    /// `Model::solve(poll)` hands on. The conditions hold a reference to `poll`, which must outlive them. They
    /// allocate nothing.
    ///
    /// @tparam F The type of the function.
    /// @param poll The function, which must outlive the conditions.
    /// @return The conditions.
    template<typename F>
        requires(PollFunction<F&>)
    [[nodiscard]] StopConditions borrowing_poll(F& poll HYLIX_LIFETIME_BOUND)
    {
        // One reference, which the invocable holds in place, with no allocation.
        return StopConditions{
            .poll =
                [&poll](const Progress& progress)
        {
            return poll(progress);
        },
        };
    }

    /// Prints the answer as its word: `continue`, `stop`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param answer The answer to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const Poll answer)
    {
        switch (answer)
        {
        case Poll::kContinue:
            sink.Append("continue");
            return;
        case Poll::kStop:
            sink.Append("stop");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `stop`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param answer The answer to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Poll answer)
    {
        return stream << absl::StrCat(answer);
    }

    /// Prints the phase as its words: `simplex`, `barrier`, `tree search`, `quadratic`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param phase The phase to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const Phase phase)
    {
        switch (phase)
        {
        case Phase::kSimplex:
            sink.Append("simplex");
            return;
        case Phase::kBarrier:
            sink.Append("barrier");
            return;
        case Phase::kTreeSearch:
            sink.Append("tree search");
            return;
        case Phase::kQuadratic:
            sink.Append("quadratic");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `tree search`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param phase The phase to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Phase phase)
    {
        return stream << absl::StrCat(phase);
    }
} // namespace hylix

/// `std::format` prints an answer as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Poll>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes the word of the answer into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param answer The answer to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Poll answer, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(answer), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a phase as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Phase>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes the words of the phase into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param phase The phase to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Phase phase, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(phase), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<Poll, char> && std::formattable<Phase, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_STOP_CONDITIONS_H_103A2D6F_5A5C_4527_BEF1_6641F09AFF35
