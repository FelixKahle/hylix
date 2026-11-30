// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Why HiGHS could not do its work: `SolveError`.
///
/// An outcome is never an error: an infeasible model, an unbounded one and a run stopped at a limit are answers.
/// `SolveError` is the one refusal of `solve`, for a run HiGHS answered with an error. It carries no type of HiGHS,
/// and prints as a sentence through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing. The model uses it.

#ifndef HYLIX_SOLVE_SOLVE_ERROR_H_3D6B60AE_18E9_4347_9D32_1706039F53DC
#define HYLIX_SOLVE_SOLVE_ERROR_H_3D6B60AE_18E9_4347_9D32_1706039F53DC

#include <concepts>
#include <format>
#include <ostream>
#include <string>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// Why HiGHS could not do its work: the model status of a run HiGHS answered with an error. It prints as a
    /// sentence.
    enum class SolveError
    {
        /// HiGHS answered the run with an error and set no model status, as where it could not start the run:
        /// `highs ended the run with no status`.
        kNoStatus,
        /// HiGHS could not load the model: `highs could not load the model`.
        kLoadError,
        /// HiGHS found the model in error: `highs found the model in error`.
        kModelError,
        /// HiGHS's presolve failed: `the presolve of highs failed`.
        kPresolveError,
        /// A solver of HiGHS failed, or HiGHS answered the run with an error under a model status that is no error:
        /// `a solver of highs failed`.
        kSolveError,
        /// HiGHS's postsolve failed: `the postsolve of highs failed`.
        kPostsolveError,
        /// HiGHS ran out of memory, and caught it: `highs ran out of memory`.
        kMemoryLimit,
    };

    /// Prints the error as a sentence: `highs found the model in error`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param error The error to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const SolveError error)
    {
        switch (error)
        {
        case SolveError::kNoStatus:
            sink.Append("highs ended the run with no status");
            return;
        case SolveError::kLoadError:
            sink.Append("highs could not load the model");
            return;
        case SolveError::kModelError:
            sink.Append("highs found the model in error");
            return;
        case SolveError::kPresolveError:
            sink.Append("the presolve of highs failed");
            return;
        case SolveError::kSolveError:
            sink.Append("a solver of highs failed");
            return;
        case SolveError::kPostsolveError:
            sink.Append("the postsolve of highs failed");
            return;
        case SolveError::kMemoryLimit:
            sink.Append("highs ran out of memory");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, a sentence, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param error The error to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const SolveError error)
    {
        return stream << absl::StrCat(error);
    }
} // namespace hylix

/// `std::format` prints an error as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::SolveError>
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

    /// Writes the sentence of the error into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param error The error to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::SolveError error, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(error), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<SolveError, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_SOLVE_ERROR_H_3D6B60AE_18E9_4347_9D32_1706039F53DC
