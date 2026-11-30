// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a run ends on: `Outcome`, a variant of five types, `Optimal`, `Stopped`, `Infeasible`, `Unbounded` and
/// `InfeasibleOrUnbounded`; why a run stopped, `StopReason`; what `solve` answers, `SolveResult`; and the four free
/// functions over the variant, `is_optimal`, `optimal_of`, `stopped_of` and `best_solution`.
///
/// A solution is reachable only from an outcome that has one: there is no solution to ask for after an infeasible
/// run. A reason prints as its words, and each outcome and `Outcome` itself as `optimal`, `stopped: time limit`,
/// `infeasible`, `unbounded` or `infeasible or unbounded`, through `AbslStringify`, `std::formatter` and
/// `operator<<`.
///
/// The file uses `solution.h`, `statistics.h`, `printing.h` and `attributes.h` of the library, and Abseil's printing.
/// The model uses it.

#ifndef HYLIX_SOLVE_OUTCOME_H_770238B3_9113_47AD_9B75_D0DD38994817
#define HYLIX_SOLVE_OUTCOME_H_770238B3_9113_47AD_9B75_D0DD38994817

#include <concepts>
#include <format>
#include <optional>
#include <ostream>
#include <string>
#include <variant>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/statistics.h"

namespace hylix
{
    /// Why a run ended before it could say whether the model has an optimum. It prints as its words.
    enum class StopReason
    {
        /// The model's time limit, `RunSettings::kTimeLimit`, was reached: `time limit`.
        kTimeLimit,
        /// An iteration limit of the model was reached: `iteration limit`.
        kIterationLimit,
        /// A limit of the tree search was reached: on its nodes, its stall nodes, its leaves or its improving
        /// solutions, which HiGHS reports alike; which of them it was is the limit the model set: `search limit`.
        kSearchLimit,
        /// The dual simplex method passed the model's objective bound: `objective bound`.
        kObjectiveBound,
        /// The tree search found a point as good as the model's objective target: `objective target`.
        kObjectiveTarget,
        /// HiGHS stopped and could not say why, or stopped a search of its own: `unknown`.
        kUnknown,
        /// The stop token of the solve was asked to stop: `stop token`.
        kStopToken,
        /// The deadline of the solve passed: `deadline`.
        kDeadline,
        /// The polled function of the solve answered `Poll::kStop`: `poll function`.
        kPollFunction,
    };

    /// The model has an optimum, within the tolerances and gaps set, and here it is. Plain data.
    struct Optimal
    {
        /// The optimal point.
        Solution solution;
        /// The dual point; present for a continuous model, absent for a model with an integer variable, one solved as
        /// its relaxation under `RunSettings::kSolveRelaxation` included.
        std::optional<DualSolution> duals;

        /// Prints the outcome as `optimal`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param outcome The outcome to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Optimal& outcome)
        {
            static_cast<void>(outcome);
            sink.Append("optimal");
        }

        /// Writes the text `AbslStringify` writes, `optimal`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param outcome The outcome to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Optimal& outcome)
        {
            return stream << absl::StrCat(outcome);
        }
    };

    /// The run ended before it could say. Plain data.
    struct Stopped
    {
        /// Why it ended.
        StopReason reason;
        /// The best feasible point the run found; absent where it found none.
        std::optional<Solution> incumbent;

        /// Prints the outcome as `stopped: time limit`, its reason after the colon.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param outcome The outcome to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Stopped& outcome)
        {
            sink.Append("stopped: ");
            AbslStringify(sink, outcome.reason);
        }

        /// Writes the text `AbslStringify` writes, `stopped: time limit`, its reason after the colon, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param outcome The outcome to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Stopped& outcome)
        {
            return stream << absl::StrCat(outcome);
        }
    };

    /// No point satisfies the model. Plain data, of no member.
    struct Infeasible
    {
        /// Prints the outcome as `infeasible`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param outcome The outcome to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Infeasible& outcome)
        {
            static_cast<void>(outcome);
            sink.Append("infeasible");
        }

        /// Writes the text `AbslStringify` writes, `infeasible`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param outcome The outcome to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Infeasible& outcome)
        {
            return stream << absl::StrCat(outcome);
        }
    };

    /// The objective has no bound. Plain data, of no member.
    struct Unbounded
    {
        /// Prints the outcome as `unbounded`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param outcome The outcome to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Unbounded& outcome)
        {
            static_cast<void>(outcome);
            sink.Append("unbounded");
        }

        /// Writes the text `AbslStringify` writes, `unbounded`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param outcome The outcome to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Unbounded& outcome)
        {
            return stream << absl::StrCat(outcome);
        }
    };

    /// The model is infeasible or unbounded, and the run showed one of the two and not which. Plain data, of no
    /// member.
    struct InfeasibleOrUnbounded
    {
        /// Prints the outcome as `infeasible or unbounded`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param outcome The outcome to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const InfeasibleOrUnbounded& outcome)
        {
            static_cast<void>(outcome);
            sink.Append("infeasible or unbounded");
        }

        /// Writes the text `AbslStringify` writes, `infeasible or unbounded`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param outcome The outcome to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const InfeasibleOrUnbounded& outcome)
        {
            return stream << absl::StrCat(outcome);
        }
    };

    /// What a run ends on: one of five answers, never an error.
    using Outcome = std::variant<Optimal, Stopped, Infeasible, Unbounded, InfeasibleOrUnbounded>;

    /// What `solve` answers: the outcome and what the run did. Plain data.
    struct SolveResult
    {
        /// What the run ended on.
        Outcome outcome;
        /// What the run did.
        SolveStatistics statistics;
    };

    /// Whether `outcome` is `Optimal`.
    ///
    /// @param outcome The outcome.
    /// @return `true` for an optimum.
    [[nodiscard]] inline bool is_optimal(const Outcome& outcome)
    {
        return std::holds_alternative<Optimal>(outcome);
    }

    /// The optimum `outcome` holds: its `Optimal`, the solution and the duals, where it is one.
    ///
    /// A copy, as `best_solution` gives one: an `Optimal` is a few words of views of the model's state, which hold as
    /// long as that state does, so the copy outlives the outcome it came from, a temporary one included.
    ///
    /// @param outcome The outcome.
    /// @return The `Optimal`; absent where the outcome is no optimum.
    [[nodiscard]] inline std::optional<Optimal> optimal_of(const Outcome& outcome)
    {
        if (const auto* const optimal = std::get_if<Optimal>(&outcome))
        {
            return *optimal;
        }
        return std::nullopt;
    }

    /// The stop `outcome` holds: its `Stopped`, the reason and the incumbent, where the run ended before it could
    /// say.
    ///
    /// A copy, as `optimal_of` gives one: a `Stopped` is a reason and a few words of views of the model's state.
    ///
    /// @param outcome The outcome.
    /// @return The `Stopped`; absent where the outcome is no stop.
    [[nodiscard]] inline std::optional<Stopped> stopped_of(const Outcome& outcome)
    {
        if (const auto* const stopped = std::get_if<Stopped>(&outcome))
        {
            return *stopped;
        }
        return std::nullopt;
    }

    /// The best point `outcome` holds: the solution of `Optimal`, or the incumbent of `Stopped`.
    ///
    /// @param outcome The outcome.
    /// @return The point; absent where the outcome holds none.
    [[nodiscard]] inline std::optional<Solution> best_solution(const Outcome& outcome)
    {
        if (const auto* const optimal = std::get_if<Optimal>(&outcome))
        {
            return optimal->solution;
        }
        if (const auto* const stopped = std::get_if<Stopped>(&outcome))
        {
            return stopped->incumbent;
        }
        return std::nullopt;
    }

    /// Prints the reason as its words: `time limit`, `search limit`, `stop token`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param reason The reason to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const StopReason reason)
    {
        switch (reason)
        {
        case StopReason::kTimeLimit:
            sink.Append("time limit");
            return;
        case StopReason::kIterationLimit:
            sink.Append("iteration limit");
            return;
        case StopReason::kSearchLimit:
            sink.Append("search limit");
            return;
        case StopReason::kObjectiveBound:
            sink.Append("objective bound");
            return;
        case StopReason::kObjectiveTarget:
            sink.Append("objective target");
            return;
        case StopReason::kUnknown:
            sink.Append("unknown");
            return;
        case StopReason::kStopToken:
            sink.Append("stop token");
            return;
        case StopReason::kDeadline:
            sink.Append("deadline");
            return;
        case StopReason::kPollFunction:
            sink.Append("poll function");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `time limit`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param reason The reason to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const StopReason reason)
    {
        return stream << absl::StrCat(reason);
    }

    /// Prints an outcome as the alternative it holds prints: `optimal`, `stopped: time limit`, `infeasible`,
    /// `unbounded` or `infeasible or unbounded`. Found by the lookup of its arguments' namespace, the library's, as
    /// `Outcome` is a variant of the library's types.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param outcome The outcome to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const Outcome& outcome)
    {
        std::visit([&sink](const auto& alternative)
        {
            AbslStringify(sink, alternative);
        }, outcome);
    }

    /// Writes the text `AbslStringify` writes, `optimal`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param outcome The outcome to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Outcome& outcome)
    {
        return stream << absl::StrCat(outcome);
    }
} // namespace hylix

/// `std::format` prints a reason as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::StopReason>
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

    /// Writes the words of the reason into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param reason The reason to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::StopReason reason, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(reason), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints an optimum as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Optimal>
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

    /// Writes the words of the outcome into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param outcome The outcome to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Optimal& outcome, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(outcome), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a stopped run as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Stopped>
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

    /// Writes the words of the outcome into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param outcome The outcome to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Stopped& outcome, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(outcome), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints an infeasible model as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Infeasible>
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

    /// Writes the words of the outcome into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param outcome The outcome to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Infeasible& outcome,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(outcome), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints an unbounded model as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Unbounded>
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

    /// Writes the words of the outcome into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param outcome The outcome to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Unbounded& outcome,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(outcome), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a model infeasible or unbounded as `AbslStringify` does, and takes the specification of a
/// string.
template<>
struct std::formatter<hylix::InfeasibleOrUnbounded>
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

    /// Writes the words of the outcome into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param outcome The outcome to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::InfeasibleOrUnbounded& outcome,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(outcome), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints an outcome as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Outcome>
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

    /// Writes the words of the outcome into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param outcome The outcome to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Outcome& outcome, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(outcome), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<StopReason, char>);
    static_assert(std::formattable<Optimal, char> && std::formattable<Stopped, char> &&
                  std::formattable<Infeasible, char> && std::formattable<Unbounded, char> &&
                  std::formattable<InfeasibleOrUnbounded, char> && std::formattable<Outcome, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_OUTCOME_H_770238B3_9113_47AD_9B75_D0DD38994817
