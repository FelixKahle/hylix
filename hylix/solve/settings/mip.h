// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of the tree search of a mixed-integer model: `MipSettings`, its limits, its gaps, its heuristics,
/// its cuts, its presolve and its log; and the types of their values, `RelaxationMethod` and `ProbingLifting`.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key. Each enum prints as HiGHS's word or as its name,
/// through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// HiGHS's option `mip_ipm_solver` is withheld: every word this build takes picks IPX, so only a build with HiPO can
/// act on it.
///
/// The file uses `setting.h`, `setting_words.h`, `setting_codes.h`, `limit.h`, `printing.h` and `attributes.h` of the
/// library, and Abseil's printing. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_MIP_H_C29CFB7B_6E00_480E_92F7_1F4D1E9C7131
#define HYLIX_SOLVE_SETTINGS_MIP_H_C29CFB7B_6E00_480E_92F7_1F4D1E9C7131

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
#include "hylix/solve/setting_words.h"

namespace hylix
{
    /// The method that solves a relaxation of the tree search of a mixed-integer model where no basis of an earlier
    /// relaxation is at hand, as at the root; a relaxation that has a basis is solved by the simplex method whatever is
    /// chosen. It prints as HiGHS's word.
    ///
    /// HiGHS also knows `hipo`, its own barrier method, which the build of the library leaves out because it needs a
    /// library CMake does not fetch.
    enum class RelaxationMethod
    {
        /// HiGHS chooses: at the pin, the simplex method. `choose`, HiGHS's default.
        kChoose,
        /// The simplex method: `simplex`.
        kSimplex,
        /// HiGHS's interior point method, the barrier method: `ipm`. In this build it is IPX.
        kBarrier,
        /// The interior point method IPX by name: `ipx`.
        kBarrierIpx,
    };

    /// The table of the words of `RelaxationMethod`, each as HiGHS's option takes it.
    inline constexpr std::array<SettingWord<RelaxationMethod>, 4> kRelaxationMethodWords = {{
        {.value = RelaxationMethod::kChoose, .word = "choose"},
        {.value = RelaxationMethod::kSimplex, .word = "simplex"},
        {.value = RelaxationMethod::kBarrier, .word = "ipm"},
        {.value = RelaxationMethod::kBarrierIpx, .word = "ipx"},
    }};

    /// The table of the words of `RelaxationMethod`, for the codec and the printing, found by argument-dependent
    /// lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingWord<RelaxationMethod>>
    setting_words(std::type_identity<RelaxationMethod> /*of*/)
    {
        return kRelaxationMethodWords;
    }

    /// Prints the method as HiGHS's word: `choose`, `simplex`, `ipm`, `ipx`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param method The method to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const RelaxationMethod method)
    {
        stringify_word_enum(sink, method);
    }

    /// Writes the text `AbslStringify` writes, `choose`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param method The method to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const RelaxationMethod method)
    {
        return stream << absl::StrCat(method);
    }

    /// Whether the probing of the tree search's presolve lifts the coefficients of a row where it finds implications,
    /// and whether a lifting may add coefficients the row did not have. It prints as its name.
    // HiGHS has no constant for the three codes; it reads them in `presolve/HPresolveProbing.cpp`: `-1` turns lifting
    // off (`!= -1` at lines 106 and 293), and of the rest, 0 forbids fill-in and every code above it allows it
    // (`> 0` at line 325).
    enum class ProbingLifting : std::int32_t
    {
        /// No lifting: `-1`, HiGHS's default.
        kOff = -1,
        /// Lifting that adds no coefficient to a row: `0`.
        kWithoutFillIn = 0,
        /// Lifting that may add coefficients to a row: `1`, and every greater code, which HiGHS reads alike.
        kWithFillIn = 1,
    };

    /// The table of the codes of `ProbingLifting`, each with the name it prints as.
    inline constexpr std::array<SettingCode<ProbingLifting>, 3> kProbingLiftingCodes = {{
        {.value = ProbingLifting::kOff, .name = "off"},
        {.value = ProbingLifting::kWithoutFillIn, .name = "without_fill_in"},
        {.value = ProbingLifting::kWithFillIn, .name = "with_fill_in"},
    }};

    /// The table of the codes of `ProbingLifting`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<ProbingLifting>>
    setting_codes(std::type_identity<ProbingLifting> /*of*/)
    {
        return kProbingLiftingCodes;
    }

    /// Prints the lifting as its name: `off`, `without_fill_in`, `with_fill_in`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param lifting The lifting to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const ProbingLifting lifting)
    {
        stringify_code_enum(sink, lifting);
    }

    /// Writes the text `AbslStringify` writes, `off`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param lifting The lifting to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const ProbingLifting lifting)
    {
        return stream << absl::StrCat(lifting);
    }
} // namespace hylix

/// `std::format` prints a method as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::RelaxationMethod>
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

    /// Writes HiGHS's word of the method into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param method The method to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::RelaxationMethod method,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(method), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a lifting as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::ProbingLifting>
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

    /// Writes the name of the lifting into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param lifting The lifting to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::ProbingLifting lifting,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(lifting), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(WordEnum<RelaxationMethod>);
    static_assert(std::formattable<RelaxationMethod, char>);
    static_assert(CodeEnum<ProbingLifting>);
    static_assert(std::formattable<ProbingLifting, char>);

    /// The settings of the tree search of a mixed-integer model.
    struct MipSettings
    {
        /// How many nodes the tree search may explore; a run that reaches it ends `Stopped` with
        /// `StopReason::kSearchLimit`. A limit of 0 stops the search before its root has looked for a feasible
        /// point. At least 0; no limit by default. HiGHS's `mip_max_nodes`.
        static constexpr Setting<Limit<std::int32_t>> kNodeLimit{"mip_max_nodes"};
        /// How many nodes in a row the tree search may explore whose estimate lies above the cutoff, with no
        /// improvement between; a run that reaches it ends `Stopped` with `StopReason::kSearchLimit`. HiGHS takes a
        /// limit of 0 as 1. At least 0; no limit by default. HiGHS's `mip_max_stall_nodes`.
        static constexpr Setting<Limit<std::int32_t>> kStallNodeLimit{"mip_max_stall_nodes"};
        /// The node limit of the tree search HiGHS runs, at the start of a run of a mixed-integer model whose start
        /// (`Model::set_start`) is not feasible, to complete it: the search that fixes the integer variables the start
        /// gives an integer within their bounds and looks for values of the rest. Where it ends with no point, the
        /// start is dropped. HiGHS reads it there alone. At least 0; 500 by default. HiGHS's `mip_max_start_nodes`.
        static constexpr Setting<Limit<std::int32_t>> kStartNodeLimit{"mip_max_start_nodes"};
        /// How many leaves of the tree the search may reach; a run that reaches it ends `Stopped` with
        /// `StopReason::kSearchLimit`. At least 0; no limit by default. HiGHS's `mip_max_leaves`.
        static constexpr Setting<Limit<std::int32_t>> kLeafLimit{"mip_max_leaves"};
        /// How many improving points the tree search may find; a run that finds them ends `Stopped` with
        /// `StopReason::kSearchLimit`. At least 1; no limit by default. HiGHS's `mip_max_improving_sols`.
        static constexpr Setting<Limit<std::int32_t>> kImprovingSolutionLimit{"mip_max_improving_sols"};
        /// The relative gap at which the tree search ends with its incumbent as optimal: the distance of the bound
        /// from the incumbent's objective, divided by the size of that objective. From 0 to infinity; `1e-4` by
        /// default. HiGHS's `mip_rel_gap`.
        static constexpr Setting<double> kRelativeGap{"mip_rel_gap"};
        /// The absolute gap at which the tree search ends with its incumbent as optimal: the distance of the bound
        /// from the incumbent's objective. From 0 to infinity; `1e-6` by default. HiGHS's `mip_abs_gap`.
        static constexpr Setting<double> kAbsoluteGap{"mip_abs_gap"};
        /// The share of its work the tree search spends on heuristics. From 0 to 1; `0.05` by default. HiGHS's
        /// `mip_heuristic_effort`.
        static constexpr Setting<double> kHeuristicEffort{"mip_heuristic_effort"};
        /// Whether the tree search runs the feasibility jump heuristic. `true` by default. HiGHS's
        /// `mip_heuristic_run_feasibility_jump`.
        static constexpr Setting<bool> kRunFeasibilityJump{"mip_heuristic_run_feasibility_jump"};
        /// Whether the tree search runs the heuristic RINS, which searches near the incumbent. `true` by default.
        /// HiGHS's `mip_heuristic_run_rins`.
        static constexpr Setting<bool> kRunRins{"mip_heuristic_run_rins"};
        /// Whether the tree search runs the heuristic RENS, which searches near the relaxation's point. `true` by
        /// default. HiGHS's `mip_heuristic_run_rens`.
        static constexpr Setting<bool> kRunRens{"mip_heuristic_run_rens"};
        /// Whether the tree search runs the heuristic that fixes variables by the reduced costs of the root. `true`
        /// by default. HiGHS's `mip_heuristic_run_root_reduced_cost`.
        static constexpr Setting<bool> kRunRootReducedCost{"mip_heuristic_run_root_reduced_cost"};
        /// Whether the tree search runs the rounding heuristic ZI Round. `false` by default. HiGHS's
        /// `mip_heuristic_run_zi_round`.
        static constexpr Setting<bool> kRunZiRound{"mip_heuristic_run_zi_round"};
        /// Whether the tree search runs the heuristic Shifting. `false` by default. HiGHS's
        /// `mip_heuristic_run_shifting`.
        static constexpr Setting<bool> kRunShifting{"mip_heuristic_run_shifting"};
        /// Whether the tree search detects symmetry of the model and uses it. `true` by default. HiGHS's
        /// `mip_detect_symmetry`.
        static constexpr Setting<bool> kDetectSymmetry{"mip_detect_symmetry"};
        /// Whether the tree search may restart: presolve the model again with what the root has learned, and search
        /// anew. `true` by default. HiGHS's `mip_allow_restart`.
        static constexpr Setting<bool> kAllowRestart{"mip_allow_restart"};
        /// Whether presolve runs only on the model the search starts from: the sub-searches of the heuristics, and
        /// the barrier runs of the search's relaxations, then run without it. `false` by default. HiGHS's
        /// `mip_root_presolve_only`.
        static constexpr Setting<bool> kRootPresolveOnly{"mip_root_presolve_only"};
        /// Whether the tree search may separate cuts at nodes other than the root. `true` by default. HiGHS's
        /// `mip_allow_cut_separation_at_nodes`.
        static constexpr Setting<bool> kAllowCutSeparationAtNodes{"mip_allow_cut_separation_at_nodes"};
        /// Whether the probing of the search's presolve lifts coefficients, and whether it may add some.
        /// `ProbingLifting::kOff` by default. HiGHS's `mip_lifting_for_probing`.
        static constexpr Setting<ProbingLifting> kProbingLifting{"mip_lifting_for_probing"};
        /// How many rounds a cut may stay unused in the relaxation of the search before it is removed. From 0 to
        /// 32767; 10 by default. HiGHS's `mip_lp_age_limit`.
        static constexpr Setting<std::int32_t> kRelaxationCutAgeLimit{"mip_lp_age_limit"};
        /// How many rounds a cut may stay unused in the search's pool of cuts before it is deleted. From 0 to 1000;
        /// 30 by default. HiGHS's `mip_pool_age_limit`.
        static constexpr Setting<std::int32_t> kCutPoolAgeLimit{"mip_pool_age_limit"};
        /// The count of cuts in the search's pool above which their age limit is shortened. From 1 to 2147483647;
        /// 10000 by default. HiGHS's `mip_pool_soft_limit`.
        static constexpr Setting<std::int32_t> kCutPoolSoftLimit{"mip_pool_soft_limit"};
        /// How many observations a pseudo cost of the search needs before the branching trusts it. From 0 to
        /// 2147483647; 8 by default. HiGHS's `mip_pscost_minreliable`.
        static constexpr Setting<std::int32_t> kPseudoCostReliableObservations{"mip_pscost_minreliable"};
        /// How many entries the search's table of cliques needs before its queries run in parallel. From 0 to
        /// 2147483647; 100000 by default. HiGHS's `mip_min_cliquetable_entries_for_parallelism`.
        static constexpr Setting<std::int32_t> kMinCliqueEntriesForParallelism{
            "mip_min_cliquetable_entries_for_parallelism"};
        /// The least time between two lines of the search's log. At least 0 seconds; 5 seconds by default. HiGHS's
        /// `mip_min_logging_interval`.
        static constexpr Setting<Seconds> kMinLoggingInterval{"mip_min_logging_interval"};
        /// The method that solves a relaxation of the search where no basis is at hand. `RelaxationMethod::kChoose`
        /// by default. HiGHS's `mip_lp_solver`.
        static constexpr Setting<RelaxationMethod> kRelaxationMethod{"mip_lp_solver"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_MIP_H_C29CFB7B_6E00_480E_92F7_1F4D1E9C7131
