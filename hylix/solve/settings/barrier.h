// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of the barrier method: `BarrierSettings`, its tolerances, its limit, its dualization and its
/// centring; and the type of the dualization, `BarrierDualization`.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key. The barrier method of this build is IPX
/// (`Method::kBarrier`); `ToleranceSettings::kKkt`, where it is changed, stands for its tolerances.
///
/// HiGHS's options of HiPO, its own barrier method, are withheld: `hipo_system`, `hipo_parallel_type`,
/// `hipo_parallel_force`, `hipo_parallel_forbid`, `hipo_ordering`, `hipo_factor`, `hipo_block_size` and
/// `hipo_serial_blas`. This build leaves HiPO out, since it needs a library CMake does not fetch; HiGHS takes each
/// of them, and no run reads it.
///
/// The file uses `setting.h`, `setting_codes.h`, `limit.h`, `printing.h` and `attributes.h` of the library, and
/// Abseil's printing. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_BARRIER_H_BCEEF7DA_1FBF_4A6D_BA42_EF065749FD34
#define HYLIX_SOLVE_SETTINGS_BARRIER_H_BCEEF7DA_1FBF_4A6D_BA42_EF065749FD34

#include <array>
#include <concepts>
#include <cstdint>
#include <format>
#include <ostream>
#include <span>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    /// Whether the barrier method, IPX, solves the dual of the model instead of the model. It prints as its name.
    ///
    /// HiGHS's record also takes `0`, choose, `1`, on, and `3`, a test of Filippo's, none of which this build serves:
    /// HiGHS's wrapper of IPX stops at a failed assertion on `0`, and IPX itself on `1` and `3`.
    enum class BarrierDualization : std::int32_t
    {
        /// Never: `-1`.
        kOff = -1,
        /// Where the model has more than twice as many rows as columns: `2`, HiGHS's default.
        kByShape = 2,
    };

    /// The table of the codes of `BarrierDualization`, each with the name it prints as.
    inline constexpr std::array<SettingCode<BarrierDualization>, 2> kBarrierDualizationCodes = {{
        {.value = BarrierDualization::kOff, .name = "off"},
        {.value = BarrierDualization::kByShape, .name = "by_shape"},
    }};

    /// The table of the codes of `BarrierDualization`, for the codec and the printing, found by argument-dependent
    /// lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<BarrierDualization>>
    setting_codes(std::type_identity<BarrierDualization> /*of*/)
    {
        return kBarrierDualizationCodes;
    }

    /// Prints the dualization as its name: `off`, `by_shape`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param dualization The dualization to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const BarrierDualization dualization)
    {
        stringify_code_enum(sink, dualization);
    }

    /// Writes the text `AbslStringify` writes, `off`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param dualization The dualization to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const BarrierDualization dualization)
    {
        return stream << absl::StrCat(dualization);
    }
} // namespace hylix

/// `std::format` prints a dualization as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::BarrierDualization>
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

    /// Writes the name of the dualization into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param dualization The dualization to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::BarrierDualization dualization,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(dualization), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(CodeEnum<BarrierDualization>);
    static_assert(std::formattable<BarrierDualization, char>);

    /// The settings of the barrier method.
    struct BarrierSettings
    {
        /// The tolerance of optimality by which the barrier method ends: how far its primal and dual objectives
        /// may lie apart, relative to their size. Where a crossover may follow (`RunSettings::kCrossover` is not
        /// `kOff`), the method ends only once its residuals also lie within `kCrossoverStartTolerance`. From `1e-12` to
        /// infinity; `1e-8` by default. HiGHS's `ipm_optimality_tolerance`.
        static constexpr Setting<double> kOptimalityTolerance{"ipm_optimality_tolerance"};
        /// How many iterations the barrier method may take; a run that reaches it ends `Stopped` with
        /// `StopReason::kIterationLimit`. At least 0; no limit by default. HiGHS's `ipm_iteration_limit`.
        static constexpr Setting<Limit<std::int32_t>> kIterationLimit{"ipm_iteration_limit"};
        /// How small the residuals of the barrier method's point must be, relative to the size of the bounds and of
        /// the costs, before it ends and its crossover to a basis starts; it is not read where no crossover may
        /// follow. From `1e-12` to infinity; `1e-8` by default. HiGHS's
        /// `start_crossover_tolerance`.
        static constexpr Setting<double> kCrossoverStartTolerance{"start_crossover_tolerance"};
        /// Whether the barrier method solves the dual of the model instead. `BarrierDualization::kByShape` by
        /// default. HiGHS's `ipx_dualize_strategy`.
        static constexpr Setting<BarrierDualization> kDualization{"ipx_dualize_strategy"};
        /// Whether the barrier method ends with centring steps, which move its point towards the analytic centre,
        /// and runs no crossover; where it is `true`, a continuous model is solved by the barrier method whatever
        /// `RunSettings::kMethod` says. `false` by default. HiGHS's `run_centring`.
        static constexpr Setting<bool> kCentring{"run_centring"};
        /// How many centring steps the barrier method may take. From 0 to 2147483647; 5 by default. HiGHS's
        /// `max_centring_steps`.
        static constexpr Setting<std::int32_t> kCentringStepLimit{"max_centring_steps"};
        /// The ratio of the largest to the smallest product of a value and its reduced cost below which centring
        /// ends. From 0 to infinity; 100 by default. HiGHS's `centring_ratio_tolerance`.
        static constexpr Setting<double> kCentringRatioTolerance{"centring_ratio_tolerance"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_BARRIER_H_BCEEF7DA_1FBF_4A6D_BA42_EF065749FD34
