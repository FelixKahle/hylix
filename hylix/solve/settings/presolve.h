// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of HiGHS's presolve: `PresolveSettings`, its mode, its rules, its limits on reductions and the
/// thresholds of its substitutions; and the types of their values, `PresolveMode` and `PresolveRule`.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key. Each enum prints as its name, through
/// `AbslStringify`, `std::formatter` and `operator<<`. Whether a run presolves at all is `RunSettings::kPresolve`.
///
/// HiGHS's options `presolve_remove_slacks`, `lp_presolve_requires_basis_postsolve` and
/// `use_implied_bounds_from_presolve` are withheld, since nothing reads them: their records say "redundant option!".
/// `presolve_rule_logging` is withheld as a developer's switch: it fills HiGHS's analysis of its rules, which no call
/// of the library reads. The options of iCrash, `icrash` and the seven `icrash_…`, are withheld as developer's
/// switches too: iCrash is an experiment HiGHS marks advanced, and its strategy is a word HiGHS checks only when a run
/// starts.
///
/// The file uses `setting.h`, `setting_codecs.h`, `setting_codes.h`, `flags.h`, `limit.h`, `printing.h` and
/// `attributes.h` of the library, and Abseil's printing. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_PRESOLVE_H_0090FEF0_48D3_4F7E_BB84_A5A932A3055A
#define HYLIX_SOLVE_SETTINGS_PRESOLVE_H_0090FEF0_48D3_4F7E_BB84_A5A932A3055A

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
    /// Which reductions presolve may make: a mode sets the rules on, and `PresolveSettings::kRulesOff` then switches
    /// some of them off. It prints as its name.
    enum class PresolveMode : std::int32_t
    {
        /// HiGHS chooses by the method: light for a first-order method, full otherwise: `0`, HiGHS's default.
        kChoose = 0,
        /// The initial sweep alone: empty, singleton and redundant rows, empty and fixed columns: `1`.
        kInitialSweep = 1,
        /// Every rule but dominated columns, dependent equations and free columns, the aggregator, parallel rows and
        /// columns, sparsify, probing, enumeration, dual fixing, zero cost singletons, column stuffing and
        /// Fourier-Motzkin: `2`.
        kLight = 2,
        /// Every rule: `3`.
        kFull = 3,
    };

    /// The table of the codes of `PresolveMode`, each with the name it prints as.
    inline constexpr std::array<SettingCode<PresolveMode>, 4> kPresolveModeCodes = {{
        {.value = PresolveMode::kChoose, .name = "choose"},
        {.value = PresolveMode::kInitialSweep, .name = "initial_sweep"},
        {.value = PresolveMode::kLight, .name = "light"},
        {.value = PresolveMode::kFull, .name = "full"},
    }};

    /// The table of the codes of `PresolveMode`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<PresolveMode>>
    setting_codes(std::type_identity<PresolveMode> /*of*/)
    {
        return kPresolveModeCodes;
    }

    /// Prints the mode as its name: `choose`, `initial_sweep`, `light`, `full`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param mode The mode to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const PresolveMode mode)
    {
        stringify_code_enum(sink, mode);
    }

    /// Writes the text `AbslStringify` writes, `choose`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param mode The mode to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const PresolveMode mode)
    {
        return stream << absl::StrCat(mode);
    }

    /// A rule of HiGHS's presolve, as a bit of `presolve_rule_off`; a set of them, `Flags<PresolveRule>`, switches them
    /// off. The five simplest, from `kEmptyRow` to `kFixedColumn`, are switched off in the initial sweep alone. It
    /// prints as its name.
    enum class PresolveRule : std::int32_t
    {
        /// HiGHS's rule "Empty row": the bit `1 << 0`.
        kEmptyRow = 1 << 0,
        /// HiGHS's rule "Singleton row": the bit `1 << 1`.
        kSingletonRow = 1 << 1,
        /// HiGHS's rule "Redundant row": the bit `1 << 2`.
        kRedundantRow = 1 << 2,
        /// HiGHS's rule "Empty column": the bit `1 << 3`.
        kEmptyColumn = 1 << 3,
        /// HiGHS's rule "Fixed column": the bit `1 << 4`.
        kFixedColumn = 1 << 4,
        /// HiGHS's rule "Dominated column": the bit `1 << 5`.
        kDominatedColumn = 1 << 5,
        /// HiGHS's rule "Forcing row": the bit `1 << 6`.
        kForcingRow = 1 << 6,
        /// HiGHS's rule "Forcing column": the bit `1 << 7`.
        kForcingColumn = 1 << 7,
        /// HiGHS's rule "Free column substitution": the bit `1 << 8`.
        kFreeColumnSubstitution = 1 << 8,
        /// HiGHS's rule "Doubleton equation": the bit `1 << 9`.
        kDoubletonEquation = 1 << 9,
        /// HiGHS's rule "Dependent equations": the bit `1 << 10`.
        kDependentEquations = 1 << 10,
        /// HiGHS's rule "Dependent free columns": the bit `1 << 11`.
        kDependentFreeColumns = 1 << 11,
        /// HiGHS's rule "Aggregator": the bit `1 << 12`.
        kAggregator = 1 << 12,
        /// HiGHS's rule "Parallel rows and columns": the bit `1 << 13`.
        kParallelRowsAndColumns = 1 << 13,
        /// HiGHS's rule "Sparsify": the bit `1 << 14`.
        kSparsify = 1 << 14,
        /// HiGHS's rule "Probing": the bit `1 << 15`.
        kProbing = 1 << 15,
        /// HiGHS's rule "Enumeration": the bit `1 << 16`.
        kEnumeration = 1 << 16,
        /// HiGHS's rule "Dual fixing": the bit `1 << 17`.
        kDualFixing = 1 << 17,
        /// HiGHS's rule "Zero cost singleton": the bit `1 << 18`.
        kZeroCostSingleton = 1 << 18,
        /// HiGHS's rule "Column stuffing": the bit `1 << 19`.
        kColumnStuffing = 1 << 19,
        /// HiGHS's rule "Dual-fixing probing": the bit `1 << 20`.
        kDualFixProbing = 1 << 20,
        /// HiGHS's rule "Initial sweep": the bit `1 << 21`.
        kInitialSweep = 1 << 21,
        /// HiGHS's rule "Fourier-Motzkin": the bit `1 << 22`.
        kFourierMotzkin = 1 << 22,
        /// HiGHS's rule "Weakly dominated column": the bit `1 << 23`.
        kWeaklyDominatedColumn = 1 << 23,
    };

    /// The table of the codes of `PresolveRule`, each with the name it prints as.
    inline constexpr std::array<SettingCode<PresolveRule>, 24> kPresolveRuleCodes = {{
        {.value = PresolveRule::kEmptyRow, .name = "empty_row"},
        {.value = PresolveRule::kSingletonRow, .name = "singleton_row"},
        {.value = PresolveRule::kRedundantRow, .name = "redundant_row"},
        {.value = PresolveRule::kEmptyColumn, .name = "empty_column"},
        {.value = PresolveRule::kFixedColumn, .name = "fixed_column"},
        {.value = PresolveRule::kDominatedColumn, .name = "dominated_column"},
        {.value = PresolveRule::kForcingRow, .name = "forcing_row"},
        {.value = PresolveRule::kForcingColumn, .name = "forcing_column"},
        {.value = PresolveRule::kFreeColumnSubstitution, .name = "free_column_substitution"},
        {.value = PresolveRule::kDoubletonEquation, .name = "doubleton_equation"},
        {.value = PresolveRule::kDependentEquations, .name = "dependent_equations"},
        {.value = PresolveRule::kDependentFreeColumns, .name = "dependent_free_columns"},
        {.value = PresolveRule::kAggregator, .name = "aggregator"},
        {.value = PresolveRule::kParallelRowsAndColumns, .name = "parallel_rows_and_columns"},
        {.value = PresolveRule::kSparsify, .name = "sparsify"},
        {.value = PresolveRule::kProbing, .name = "probing"},
        {.value = PresolveRule::kEnumeration, .name = "enumeration"},
        {.value = PresolveRule::kDualFixing, .name = "dual_fixing"},
        {.value = PresolveRule::kZeroCostSingleton, .name = "zero_cost_singleton"},
        {.value = PresolveRule::kColumnStuffing, .name = "column_stuffing"},
        {.value = PresolveRule::kDualFixProbing, .name = "dual_fix_probing"},
        {.value = PresolveRule::kInitialSweep, .name = "initial_sweep"},
        {.value = PresolveRule::kFourierMotzkin, .name = "fourier_motzkin"},
        {.value = PresolveRule::kWeaklyDominatedColumn, .name = "weakly_dominated_column"},
    }};

    /// The table of the codes of `PresolveRule`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<PresolveRule>>
    setting_codes(std::type_identity<PresolveRule> /*of*/)
    {
        return kPresolveRuleCodes;
    }

    /// Prints the rule as its name: `empty_row`, `singleton_row`, `redundant_row`, `empty_column`, `fixed_column`,
    /// `dominated_column`, `forcing_row`, `forcing_column`, `free_column_substitution`, `doubleton_equation`,
    /// `dependent_equations`, `dependent_free_columns`, `aggregator`, `parallel_rows_and_columns`, `sparsify`,
    /// `probing`, `enumeration`, `dual_fixing`, `zero_cost_singleton`, `column_stuffing`, `dual_fix_probing`,
    /// `initial_sweep`, `fourier_motzkin`, `weakly_dominated_column`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param rule The rule to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const PresolveRule rule)
    {
        stringify_code_enum(sink, rule);
    }

    /// Writes the text `AbslStringify` writes, `empty_row`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param rule The rule to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const PresolveRule rule)
    {
        return stream << absl::StrCat(rule);
    }
} // namespace hylix

/// `std::format` prints a mode as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::PresolveMode>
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

    /// Writes the name of the mode into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param mode The mode to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::PresolveMode mode, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(mode), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a rule as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::PresolveRule>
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

    /// Writes the name of the rule into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param rule The rule to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::PresolveRule rule, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(rule), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(CodeEnum<PresolveMode>);
    static_assert(std::formattable<PresolveMode, char>);
    static_assert(BitEnum<PresolveRule>);
    static_assert(std::formattable<PresolveRule, char>);
    static_assert(std::ranges::forward_range<Flags<PresolveRule>> && std::ranges::borrowed_range<Flags<PresolveRule>>);
    static_assert(std::formattable<Flags<PresolveRule>, char>);

    /// The settings of HiGHS's presolve.
    struct PresolveSettings
    {
        /// Which reductions presolve may make. `PresolveMode::kChoose` by default. HiGHS's `presolve_mode`.
        static constexpr Setting<PresolveMode> kMode{"presolve_mode"};
        /// How many reductions presolve may make before it stops. It counts them between its steps, after its
        /// initial sweep, which runs whatever the limit, so it may make a few more; a limit of 0 leaves the model as
        /// the initial sweep leaves it. From 0 to 2147483646, the counts a `Limit` takes; no limit by default, which
        /// HiGHS writes as `-1`. HiGHS's `presolve_reduction_limit`.
        static constexpr Setting<Limit<std::int32_t>, LimitNoneAsMinusOne<0, 2147483646>> kReductionLimit{
            "presolve_reduction_limit"};
        /// How many further reductions the presolve of a restart of the tree search may make. From 1 to 1073741823,
        /// half the largest `std::int32_t`, narrower than HiGHS's record, for two reasons: the record takes 0, and
        /// the tree search then stops at a failed assertion, since it would restart for ever; and the search adds the
        /// count of reductions already made to the limit, in the same 32 bits, so half the range is left for that
        /// count. No limit by default, which HiGHS writes as `-1`, for a caller who wants none. HiGHS's
        /// `restart_presolve_reduction_limit`.
        static constexpr Setting<Limit<std::int32_t>, LimitNoneAsMinusOne<1, 1073741823>> kRestartReductionLimit{
            "restart_presolve_reduction_limit"};
        /// The rules presolve may not use, beyond those its mode leaves out. The empty set by default. HiGHS's
        /// `presolve_rule_off`.
        static constexpr Setting<Flags<PresolveRule>> kRulesOff{"presolve_rule_off"};
        /// How many coefficients a substitution of presolve may add to the matrix. From 0 to 2147483647; 10 by
        /// default. HiGHS's `presolve_substitution_maxfillin`.
        static constexpr Setting<std::int32_t> kSubstitutionFillIn{"presolve_substitution_maxfillin"};
        /// The threshold of the pivoting of presolve's substitutions: a coefficient is substituted on only where it
        /// is at least this share of the largest of its row. From `8e-4` to `0.5`; `0.01` by default. HiGHS's
        /// `presolve_pivot_threshold`.
        static constexpr Setting<double> kPivotThreshold{"presolve_pivot_threshold"};
        /// Whether the Fourier and Motzkin elimination of presolve may eliminate a variable that has a cost, by
        /// moving its cost into a new variable. `false` by default. HiGHS's `presolve_fm_obj_reformulation`.
        static constexpr Setting<bool> kFourierMotzkinObjective{"presolve_fm_obj_reformulation"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_PRESOLVE_H_0090FEF0_48D3_4F7E_BB84_A5A932A3055A
