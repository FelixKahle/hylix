// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a model finds of a point: `PointAssessment`, the answer of `Model::assess`.
///
/// It is HiGHS's own judgement of a point, the one HiGHS makes of a start it is handed: whether the point lies within
/// every bound and every row of the model as it stands, and whether every integer variable is integral, each by the
/// model's tolerances. It prints as its word through `AbslStringify`, `std::formatter` and `operator<<`, and hashes as
/// its value.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing. The model uses it; `hylix.h`
/// names it.

#ifndef HYLIX_SOLVE_POINT_ASSESSMENT_H_B71B07F6_9989_4170_9F23_DC4DA4C4620A
#define HYLIX_SOLVE_POINT_ASSESSMENT_H_B71B07F6_9989_4170_9F23_DC4DA4C4620A

#include <concepts>
#include <cstdint>
#include <format>
#include <ostream>
#include <string>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// What a model finds of a point: feasible; integral but outside a bound or a row; or not integral. It prints as
    /// its word.
    ///
    /// HiGHS tells whether every integer variable is integral apart from whether the point is feasible, but a point
    /// that is not integral is not told within its bounds and rows or not: so the three cases, and no fourth.
    enum class PointAssessment : std::uint8_t
    {
        /// Within every bound and every row, and every integer variable integral: `feasible`.
        kFeasible,
        /// Every integer variable integral, but a bound or a row broken: `infeasible`.
        kInfeasible,
        /// An integer variable not integral; whether a bound or a row is broken besides is not told: `fractional`.
        kFractional,
    };

    /// Prints the assessment as its word: `feasible`, `infeasible`, `fractional`; a value that is no enumerator as
    /// its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param assessment The assessment to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const PointAssessment assessment)
    {
        switch (assessment)
        {
        case PointAssessment::kFeasible:
            sink.Append("feasible");
            return;
        case PointAssessment::kInfeasible:
            sink.Append("infeasible");
            return;
        case PointAssessment::kFractional:
            sink.Append("fractional");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(assessment)));
    }

    /// Writes the text `AbslStringify` writes, `feasible`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param assessment The assessment to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const PointAssessment assessment)
    {
        return stream << absl::StrCat(assessment);
    }
} // namespace hylix

/// `std::format` prints an assessment as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::PointAssessment>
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

    /// Writes the word of the assessment into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param assessment The assessment to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::PointAssessment assessment,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(assessment), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<PointAssessment, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_POINT_ASSESSMENT_H_B71B07F6_9989_4170_9F23_DC4DA4C4620A
