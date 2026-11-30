// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of the first-order methods: `FirstOrderSettings`, their limit, tolerance, scaling, restarts and step
/// size; and the types of their values, `FirstOrderScaling` and `FirstOrderStepSize`.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key, and says which of the two first-order methods reads
/// it: cuPDLP-C (`Method::kFirstOrder`) or HiGHS's own HiPDLP (`Method::kFirstOrderHiPdlp`). Each enum prints as its
/// name, through `AbslStringify`, `std::formatter` and `operator<<`. `ToleranceSettings::kKkt`, where it is changed,
/// stands for their tolerances.
///
/// HiGHS's option `pdlp_restart_strategy` is withheld, since no run changes by it: cuPDLP-C does not read it, and
/// HiPDLP restarts by Halpern's scheme whatever it says.
///
/// The file uses `setting.h`, `setting_codecs.h`, `setting_codes.h`, `flags.h`, `limit.h`, `printing.h` and
/// `attributes.h` of the library, and Abseil's printing. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_FIRST_ORDER_H_6F307975_36A0_4E61_A2F8_407DA5002B10
#define HYLIX_SOLVE_SETTINGS_FIRST_ORDER_H_6F307975_36A0_4E61_A2F8_407DA5002B10

#include <array>
#include <concepts>
#include <cstdint>
#include <format>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    /// A way HiGHS's first-order method HiPDLP (`Method::kFirstOrderHiPdlp`) scales the model; a set of them is
    /// `Flags<FirstOrderScaling>`. cuPDLP-C (`Method::kFirstOrder`) reads none of them. It prints as its name.
    enum class FirstOrderScaling : std::int32_t
    {
        /// Ruiz's scaling, by the largest value of each row and column, repeated: the bit `1`.
        kRuiz = 1,
        /// Scaling by the two-norm of each row and column: the bit `2`.
        kL2 = 2,
        /// Pock and Chambolle's scaling: the bit `4`.
        kPockChambolle = 4,
    };

    /// The table of the codes of `FirstOrderScaling`, each with the name it prints as.
    inline constexpr std::array<SettingCode<FirstOrderScaling>, 3> kFirstOrderScalingCodes = {{
        {.value = FirstOrderScaling::kRuiz, .name = "ruiz"},
        {.value = FirstOrderScaling::kL2, .name = "l2"},
        {.value = FirstOrderScaling::kPockChambolle, .name = "pock_chambolle"},
    }};

    /// The table of the codes of `FirstOrderScaling`, for the codec and the printing, found by argument-dependent
    /// lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<FirstOrderScaling>>
    setting_codes(std::type_identity<FirstOrderScaling> /*of*/)
    {
        return kFirstOrderScalingCodes;
    }

    /// Prints the scaling as its name: `ruiz`, `l2`, `pock_chambolle`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param scaling The scaling to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const FirstOrderScaling scaling)
    {
        stringify_code_enum(sink, scaling);
    }

    /// Writes the text `AbslStringify` writes, `ruiz`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param scaling The scaling to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const FirstOrderScaling scaling)
    {
        return stream << absl::StrCat(scaling);
    }

    /// How HiGHS's first-order method HiPDLP (`Method::kFirstOrderHiPdlp`) chooses the size of its steps. cuPDLP-C
    /// (`Method::kFirstOrder`) does not read it. It prints as its name.
    ///
    /// HiGHS's record also takes `2`, the rule of Malitsky and Pock, which this build serves as PID, as it does `1`;
    /// the library leaves it out.
    enum class FirstOrderStepSize : std::int32_t
    {
        /// A fixed step size: `0`.
        kFixed = 0,
        /// An adaptive step size: `1`, HiGHS's default, which HiPDLP serves with the PID controller.
        kAdaptive = 1,
        /// A step size chosen by a PID controller: `3`.
        kPid = 3,
    };

    /// The table of the codes of `FirstOrderStepSize`, each with the name it prints as.
    inline constexpr std::array<SettingCode<FirstOrderStepSize>, 3> kFirstOrderStepSizeCodes = {{
        {.value = FirstOrderStepSize::kFixed, .name = "fixed"},
        {.value = FirstOrderStepSize::kAdaptive, .name = "adaptive"},
        {.value = FirstOrderStepSize::kPid, .name = "pid"},
    }};

    /// The table of the codes of `FirstOrderStepSize`, for the codec and the printing, found by argument-dependent
    /// lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<FirstOrderStepSize>>
    setting_codes(std::type_identity<FirstOrderStepSize> /*of*/)
    {
        return kFirstOrderStepSizeCodes;
    }

    /// Prints the step as its name: `fixed`, `adaptive`, `pid`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param step The step to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const FirstOrderStepSize step)
    {
        stringify_code_enum(sink, step);
    }

    /// Writes the text `AbslStringify` writes, `fixed`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param step The step to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const FirstOrderStepSize step)
    {
        return stream << absl::StrCat(step);
    }
} // namespace hylix

/// `std::format` prints a scaling as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::FirstOrderScaling>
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

    /// Writes the name of the scaling into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param scaling The scaling to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::FirstOrderScaling scaling,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(scaling), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a step as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::FirstOrderStepSize>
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

    /// Writes the name of the step into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param step The step to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::FirstOrderStepSize step,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(step), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(BitEnum<FirstOrderScaling>);
    static_assert(std::formattable<FirstOrderScaling, char>);
    static_assert(std::ranges::forward_range<Flags<FirstOrderScaling>> &&
                  std::ranges::borrowed_range<Flags<FirstOrderScaling>>);
    static_assert(std::formattable<Flags<FirstOrderScaling>, char>);
    static_assert(CodeEnum<FirstOrderStepSize>);
    static_assert(std::formattable<FirstOrderStepSize, char>);

    /// The settings of the first-order methods.
    struct FirstOrderSettings
    {
        /// How many iterations a first-order method may take; a run that reaches it ends `Stopped` with
        /// `StopReason::kIterationLimit`. Both methods read it. At least 0; no limit by default. HiGHS's
        /// `pdlp_iteration_limit`.
        static constexpr Setting<Limit<std::int32_t>> kIterationLimit{"pdlp_iteration_limit"};
        /// The tolerance by which a first-order method ends: the relative gap of the objectives for cuPDLP-C, the
        /// tolerance of every measure for HiPDLP. From `1e-10` to infinity; `1e-7` by default. HiGHS's
        /// `pdlp_optimality_tolerance`.
        static constexpr Setting<double> kOptimalityTolerance{"pdlp_optimality_tolerance"};
        /// How HiPDLP scales the model; the empty set scales nothing. cuPDLP-C does not read it.
        /// `{kRuiz, kPockChambolle}` by default, HiGHS's `5`. HiGHS's `pdlp_scaling_mode`.
        static constexpr Setting<Flags<FirstOrderScaling>> kScaling{"pdlp_scaling_mode"};
        /// How many rounds of Ruiz's scaling HiPDLP makes. cuPDLP-C does not read it. From 0 to 2147483647; 10 by
        /// default. HiGHS's `pdlp_ruiz_iterations`.
        static constexpr Setting<std::int32_t> kRuizIterations{"pdlp_ruiz_iterations"};
        /// Whether cuPDLP-C restarts. HiPDLP does not read it. `true` by default. HiGHS's
        /// `pdlp_cupdlpc_restart_method`, which takes off as `0` and on as `1`, its default, or `2`, which this
        /// build, with no GPU, serves alike.
        static constexpr Setting<bool, SwitchAsCode> kRestart{"pdlp_cupdlpc_restart_method"};
        /// How HiPDLP chooses the size of its steps. cuPDLP-C does not read it. `FirstOrderStepSize::kAdaptive` by
        /// default. HiGHS's `pdlp_step_size_strategy`.
        static constexpr Setting<FirstOrderStepSize> kStepSize{"pdlp_step_size_strategy"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_FIRST_ORDER_H_6F307975_36A0_4E61_A2F8_407DA5002B10
