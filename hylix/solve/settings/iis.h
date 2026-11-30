// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of HiGHS's search for an irreducible infeasible subsystem: `IisSettings`, its strategy and its time
/// limit; the type of a strategy, `IisStrategy`; and the codec of a set of them, `IisStrategyAsBits`, which admits
/// the sets HiGHS's code takes.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key. A strategy prints as its name, and a set of them as
/// their names in braces, through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `setting.h`, `setting_codes.h`, `flags.h`, `limit.h`, `printing.h` and `attributes.h` of the
/// library, and Abseil's checks and printing. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_IIS_H_950C383B_49D6_46D6_B28F_4BF92BEA36DE
#define HYLIX_SOLVE_SETTINGS_IIS_H_950C383B_49D6_46D6_B28F_4BF92BEA36DE

#include <array>
#include <concepts>
#include <cstdint>
#include <format>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <type_traits>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    /// A way HiGHS looks for an irreducible infeasible subsystem of an infeasible model; a set of them is
    /// `Flags<IisStrategy>`. It prints as its name.
    ///
    /// The empty set is HiGHS's light test alone: a variable whose bounds cross, an empty row that excludes 0, or a
    /// row whose bounds the bounds of its variables cannot meet. Any set that is not empty goes on where the light
    /// test finds nothing: HiGHS solves the model first, where its last solve did not end infeasible, to establish
    /// that it is, and then looks for a subsystem as the flags say. Such a set holds `kFromLp` or `kIrreducible`, or
    /// HiGHS has nothing to do there and stops at an assertion of its own: `IisStrategyAsBits` admits no other.
    ///
    /// Whatever the flags, HiGHS reduces a subsystem and proves it infeasible on its continuous form: a subsystem of
    /// a mixed-integer model is one of its relaxation.
    ///
    /// HiGHS's record also takes the bit `1`, to start from the dual ray, whose code HiGHS has switched off at the
    /// pin (`HighsInterface.cpp:2073-2076`): alone it makes HiGHS solve the model and find no subsystem. The library
    /// leaves it out.
    enum class IisStrategy : std::int32_t
    {
        /// Find a set of infeasible rows from an elastic form of the model, which minimises how far each bound is
        /// broken: the bit `2`.
        kFromLp = 2,
        /// Reduce the rows found, or every row where no set was found, until the subsystem is irreducible: no row or
        /// bound of it can be dropped and leave it infeasible: the bit `4`.
        kIrreducible = 4,
        /// Look at the bounds of the variables before the rows, in the light test and in the reduction: the bit `8`.
        kColumnPriority = 8,
        /// For a mixed-integer model, find a subsystem of its relaxation, every variable taken as continuous in the
        /// elastic form: the bit `16`.
        kRelaxation = 16,
    };

    /// The table of the codes of `IisStrategy`, each with the name it prints as.
    inline constexpr std::array<SettingCode<IisStrategy>, 4> kIisStrategyCodes = {{
        {.value = IisStrategy::kFromLp, .name = "from_lp"},
        {.value = IisStrategy::kIrreducible, .name = "irreducible"},
        {.value = IisStrategy::kColumnPriority, .name = "column_priority"},
        {.value = IisStrategy::kRelaxation, .name = "relaxation"},
    }};

    /// The table of the codes of `IisStrategy`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<IisStrategy>>
    setting_codes(std::type_identity<IisStrategy> /*of*/)
    {
        return kIisStrategyCodes;
    }

    /// Prints the strategy as its name: `from_lp`, `irreducible`, `column_priority`, `relaxation`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param strategy The strategy to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const IisStrategy strategy)
    {
        stringify_code_enum(sink, strategy);
    }

    /// Writes the text `AbslStringify` writes, `from_lp`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param strategy The strategy to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const IisStrategy strategy)
    {
        return stream << absl::StrCat(strategy);
    }
} // namespace hylix

/// `std::format` prints a strategy as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::IisStrategy>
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

    /// Writes the name of the strategy into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param strategy The strategy to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::IisStrategy strategy,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(strategy), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    /// A set of strategies of the search for an infeasible subsystem travels as its bits, as `SettingCodec` writes any
    /// set, but HiGHS's code takes fewer sets than its record: a set that is not empty makes HiGHS go past the light
    /// test, and where it holds neither `kFromLp` nor `kIrreducible` HiGHS has nothing to do there and stops at an
    /// assertion of its own (`Highs::getIisInterfaceReturn`, of a subsystem it never made valid). So the codec admits
    /// the empty set and every set that holds one of the two.
    struct IisStrategyAsBits
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// Whether `strategy` is one HiGHS's code takes: no bit but those of enumerators, and empty or holding
        /// `kFromLp` or `kIrreducible`.
        ///
        /// @param strategy The set.
        /// @return `true` where HiGHS takes it.
        [[nodiscard]] static constexpr bool admits(const Flags<IisStrategy> strategy)
        {
            return SettingCodec<Flags<IisStrategy>>::admits(strategy) &&
                (strategy.empty() || strategy.has(IisStrategy::kFromLp) || strategy.has(IisStrategy::kIrreducible));
        }

        /// What a set `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return "which is not empty and holds neither from_lp nor irreducible, or sets a bit of no enumerator";
        }

        /// The set as HiGHS holds it.
        ///
        /// @param strategy The set.
        /// @return Its bits.
        /// @pre `admits(strategy)`.
        [[nodiscard]] static std::int32_t encode(const Flags<IisStrategy> strategy)
        {
            DCHECK(admits(strategy)) << "called `IisStrategyAsBits::encode` with " << absl::StrCat(strategy) << ", "
                                     << refusal();

            return SettingCodec<Flags<IisStrategy>>::encode(strategy);
        }

        /// The set HiGHS holds.
        ///
        /// @param encoded The bits.
        /// @return The set of the strategies whose bits are set.
        /// @pre `encoded` sets no bit but those of enumerators.
        [[nodiscard]] static Flags<IisStrategy> decode(const std::int32_t encoded)
        {
            return SettingCodec<Flags<IisStrategy>>::decode(encoded);
        }
    };

    static_assert(BitEnum<IisStrategy>);
    static_assert(std::formattable<IisStrategy, char>);
    static_assert(std::ranges::forward_range<Flags<IisStrategy>> && std::ranges::borrowed_range<Flags<IisStrategy>>);
    static_assert(std::formattable<Flags<IisStrategy>, char>);

    /// The settings of HiGHS's search for an irreducible infeasible subsystem.
    struct IisSettings
    {
        /// How HiGHS looks for the subsystem; HiGHS reads it when it computes an irreducible infeasible subsystem.
        /// The empty set, the light test alone, by default. Its range is the empty set and every set that holds
        /// `IisStrategy::kFromLp` or `IisStrategy::kIrreducible`, narrower than HiGHS's record, whose every set of
        /// the bits `0` to `31` HiGHS's code does not take. HiGHS's `iis_strategy`.
        static constexpr Setting<Flags<IisStrategy>, IisStrategyAsBits> kStrategy{"iis_strategy"};
        /// How long the search for an irreducible infeasible subsystem may take past the light test; HiGHS reads it
        /// there alone, as the time limit of the solves the search makes, counted from its start, in place of
        /// `RunSettings::kTimeLimit`: the solve that establishes the model infeasible, those of the elastic form, and
        /// what is left for the reduction. The check HiGHS makes of a subsystem it found, which solves the subsystem
        /// once and once more per bound of it, runs with no time limit, as does the light test. At least 0 seconds;
        /// no limit by default. HiGHS's `iis_time_limit`.
        static constexpr Setting<Limit<Seconds>> kTimeLimit{"iis_time_limit"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_IIS_H_950C383B_49D6_46D6_B28F_4BF92BEA36DE
