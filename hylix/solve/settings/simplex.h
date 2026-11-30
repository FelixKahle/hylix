// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of the simplex method: `SimplexSettings`, its strategy, scaling, edge weights, limits, its handling
/// of the model, its pricing and its factorisation; and the types of their values, `SimplexStrategy`,
/// `SimplexScaling`, `EdgeWeight`, `SimplexPricing` and `SimplexUnscaledSolution`.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key. Each enum's enumerators have HiGHS's codes as their
/// values, and it prints as its name, through `AbslStringify`, `std::formatter` and `operator<<`. The simplex method
/// solves a continuous model, and the relaxations of the tree search; a setting of the tree search's relaxations is
/// said where the setting holds there too.
///
/// HiGHS's options `simplex_crash_strategy`, `allowed_cost_scale_factor`, `dual_steepest_edge_weight_error_tolerance`
/// and `use_original_HFactor_logic` are withheld, since no run of HiGHS changes by them: nothing reads the first, the
/// fourth or, since its call is commented out, the second, and the third gates a line of HiGHS's developer log
/// alone. `cost_scale_factor` is withheld as a developer's switch: any value but 0 makes every run of the simplex
/// method end in error.
///
/// The file uses `setting.h`, `setting_codecs.h`, `setting_codes.h`, `limit.h`, `on_off_choose.h`, `printing.h` and
/// `attributes.h` of the library, and Abseil's printing. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_SIMPLEX_H_64CD8264_5753_4203_8199_F2CC8D27350F
#define HYLIX_SOLVE_SETTINGS_SIMPLEX_H_64CD8264_5753_4203_8199_F2CC8D27350F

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
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/setting_codecs.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    /// Which simplex method a run of the simplex method uses, and how it uses threads. It prints as its name.
    enum class SimplexStrategy : std::int32_t
    {
        /// HiGHS chooses by the start: the primal method where the start is primal feasible, the dual otherwise: `0`.
        kChoose = 0,
        /// The dual simplex method, serial: `1`, HiGHS's default.
        kDual = 1,
        /// The dual simplex method, its iterations run in parallel by tasks (SIP): `2`.
        kDualParallelSingleIteration = 2,
        /// The dual simplex method, several iterations at once in parallel (PAMI): `3`.
        kDualParallelMultipleIterations = 3,
        /// The primal simplex method: `4`.
        kPrimal = 4,
    };

    /// The table of the codes of `SimplexStrategy`, each with the name it prints as.
    inline constexpr std::array<SettingCode<SimplexStrategy>, 5> kSimplexStrategyCodes = {{
        {.value = SimplexStrategy::kChoose, .name = "choose"},
        {.value = SimplexStrategy::kDual, .name = "dual"},
        {.value = SimplexStrategy::kDualParallelSingleIteration, .name = "dual_parallel_single_iteration"},
        {.value = SimplexStrategy::kDualParallelMultipleIterations, .name = "dual_parallel_multiple_iterations"},
        {.value = SimplexStrategy::kPrimal, .name = "primal"},
    }};

    /// The table of the codes of `SimplexStrategy`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<SimplexStrategy>>
    setting_codes(std::type_identity<SimplexStrategy> /*of*/)
    {
        return kSimplexStrategyCodes;
    }

    /// Prints the strategy as its name: `choose`, `dual`, `dual_tasks`, `dual_multi`, `primal`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param strategy The strategy to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const SimplexStrategy strategy)
    {
        stringify_code_enum(sink, strategy);
    }

    /// Writes the text `AbslStringify` writes, `choose`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param strategy The strategy to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const SimplexStrategy strategy)
    {
        return stream << absl::StrCat(strategy);
    }

    /// How the simplex method scales the model before it solves it; a matrix whose every value lies between `0.2` and
    /// `5` in size is not scaled. It prints as its name.
    enum class SimplexScaling : std::int32_t
    {
        /// No scaling: `0`.
        kOff = 0,
        /// HiGHS chooses: a scaling of another strategy the model already has is kept, and a model with none gets
        /// forced equilibration: `1`.
        kChoose = 1,
        /// Equilibration, abandoned where it improves the model's numbers too little: `2`, HiGHS's default.
        kEquilibration = 2,
        /// Equilibration, kept however little it improves them: `3`.
        kForcedEquilibration = 3,
        /// Scaling by the largest value of each row and column: `4`.
        kMaxValue = 4,
    };

    /// The table of the codes of `SimplexScaling`, each with the name it prints as.
    inline constexpr std::array<SettingCode<SimplexScaling>, 5> kSimplexScalingCodes = {{
        {.value = SimplexScaling::kOff, .name = "off"},
        {.value = SimplexScaling::kChoose, .name = "choose"},
        {.value = SimplexScaling::kEquilibration, .name = "equilibration"},
        {.value = SimplexScaling::kForcedEquilibration, .name = "forced_equilibration"},
        {.value = SimplexScaling::kMaxValue, .name = "max_value"},
    }};

    /// The table of the codes of `SimplexScaling`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<SimplexScaling>>
    setting_codes(std::type_identity<SimplexScaling> /*of*/)
    {
        return kSimplexScalingCodes;
    }

    /// Prints the scaling as its name: `off`, `choose`, `equilibration`, `forced_equilibration`, `max_value`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param scaling The scaling to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const SimplexScaling scaling)
    {
        stringify_code_enum(sink, scaling);
    }

    /// Writes the text `AbslStringify` writes, `off`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param scaling The scaling to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const SimplexScaling scaling)
    {
        return stream << absl::StrCat(scaling);
    }

    /// The edge weights by which the simplex method prices: which entering or leaving candidate it judges best. It
    /// prints as its name.
    enum class EdgeWeight : std::int32_t
    {
        /// HiGHS chooses: the dual method starts with steepest edge and may switch to Devex, the primal method uses
        /// Devex: `-1`, HiGHS's default.
        kChoose = -1,
        /// Dantzig's rule, every weight one: `0`.
        kDantzig = 0,
        /// Devex weights: `1`.
        kDevex = 1,
        /// Steepest edge weights, kept throughout: `2`.
        kSteepestEdge = 2,
    };

    /// The table of the codes of `EdgeWeight`, each with the name it prints as.
    inline constexpr std::array<SettingCode<EdgeWeight>, 4> kEdgeWeightCodes = {{
        {.value = EdgeWeight::kChoose, .name = "choose"},
        {.value = EdgeWeight::kDantzig, .name = "dantzig"},
        {.value = EdgeWeight::kDevex, .name = "devex"},
        {.value = EdgeWeight::kSteepestEdge, .name = "steepest_edge"},
    }};

    /// The table of the codes of `EdgeWeight`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<EdgeWeight>>
    setting_codes(std::type_identity<EdgeWeight> /*of*/)
    {
        return kEdgeWeightCodes;
    }

    /// Prints the weight as its name: `choose`, `dantzig`, `devex`, `steepest_edge`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param weight The weight to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const EdgeWeight weight)
    {
        stringify_code_enum(sink, weight);
    }

    /// Writes the text `AbslStringify` writes, `choose`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param weight The weight to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const EdgeWeight weight)
    {
        return stream << absl::StrCat(weight);
    }

    /// How the simplex method computes the row of its pivot (its PRICE): by columns or by rows of the matrix, and
    /// whether it may switch between them by the density of the vectors. It prints as its name.
    enum class SimplexPricing : std::int32_t
    {
        /// By columns: `0`.
        kColumn = 0,
        /// By rows: `1`.
        kRow = 1,
        /// By rows, switching to a dense row-wise form where the result fills in: `2`.
        kRowSwitch = 2,
        /// By rows with that switch, or by columns where the vector is dense: `3`, HiGHS's default.
        kRowSwitchColumnSwitch = 3,
    };

    /// The table of the codes of `SimplexPricing`, each with the name it prints as.
    inline constexpr std::array<SettingCode<SimplexPricing>, 4> kSimplexPricingCodes = {{
        {.value = SimplexPricing::kColumn, .name = "column"},
        {.value = SimplexPricing::kRow, .name = "row"},
        {.value = SimplexPricing::kRowSwitch, .name = "row_switch"},
        {.value = SimplexPricing::kRowSwitchColumnSwitch, .name = "row_switch_column_switch"},
    }};

    /// The table of the codes of `SimplexPricing`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<SimplexPricing>>
    setting_codes(std::type_identity<SimplexPricing> /*of*/)
    {
        return kSimplexPricingCodes;
    }

    /// Prints the pricing as its name: `column`, `row`, `row_switch`, `row_switch_column_switch`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param pricing The pricing to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const SimplexPricing pricing)
    {
        stringify_code_enum(sink, pricing);
    }

    /// Writes the text `AbslStringify` writes, `column`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param pricing The pricing to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const SimplexPricing pricing)
    {
        return stream << absl::StrCat(pricing);
    }

    /// What the simplex method does with the point of a scaled model, which may break the tolerances once unscaled. It
    /// prints as its name.
    enum class SimplexUnscaledSolution : std::int32_t
    {
        /// Solve the scaled model and take its point, unscaled, as it is: `0`.
        kNone = 0,
        /// Solve the scaled model, and where its point unscaled breaks a tolerance, solve on from it unscaled:
        /// `1`, HiGHS's default.
        kRefine = 1,
        /// Solve the unscaled model, with the factorisation of the scaled one: `2`.
        kDirect = 2,
    };

    /// The table of the codes of `SimplexUnscaledSolution`, each with the name it prints as.
    inline constexpr std::array<SettingCode<SimplexUnscaledSolution>, 3> kSimplexUnscaledSolutionCodes = {{
        {.value = SimplexUnscaledSolution::kNone, .name = "none"},
        {.value = SimplexUnscaledSolution::kRefine, .name = "refine"},
        {.value = SimplexUnscaledSolution::kDirect, .name = "direct"},
    }};

    /// The table of the codes of `SimplexUnscaledSolution`, for the codec and the printing, found by argument-dependent
    /// lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingCode<SimplexUnscaledSolution>>
    setting_codes(std::type_identity<SimplexUnscaledSolution> /*of*/)
    {
        return kSimplexUnscaledSolutionCodes;
    }

    /// Prints the solution as its name: `none`, `refine`, `direct`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param solution The solution to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const SimplexUnscaledSolution solution)
    {
        stringify_code_enum(sink, solution);
    }

    /// Writes the text `AbslStringify` writes, `none`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param solution The solution to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const SimplexUnscaledSolution solution)
    {
        return stream << absl::StrCat(solution);
    }
} // namespace hylix

/// `std::format` prints a strategy as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::SimplexStrategy>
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
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::SimplexStrategy strategy,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(strategy), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a scaling as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::SimplexScaling>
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
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::SimplexScaling scaling,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(scaling), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a weight as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::EdgeWeight>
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

    /// Writes the name of the weight into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param weight The weight to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::EdgeWeight weight, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(weight), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a pricing as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::SimplexPricing>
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

    /// Writes the name of the pricing into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param pricing The pricing to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::SimplexPricing pricing,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(pricing), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a solution as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::SimplexUnscaledSolution>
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

    /// Writes the name of the solution into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param solution The solution to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::SimplexUnscaledSolution solution,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(solution), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(CodeEnum<SimplexStrategy>);
    static_assert(std::formattable<SimplexStrategy, char>);
    static_assert(CodeEnum<SimplexScaling>);
    static_assert(std::formattable<SimplexScaling, char>);
    static_assert(CodeEnum<EdgeWeight>);
    static_assert(std::formattable<EdgeWeight, char>);
    static_assert(CodeEnum<SimplexPricing>);
    static_assert(std::formattable<SimplexPricing, char>);
    static_assert(CodeEnum<SimplexUnscaledSolution>);
    static_assert(std::formattable<SimplexUnscaledSolution, char>);

    /// The settings of the simplex method.
    struct SimplexSettings
    {
        /// Which simplex method a run uses, and how it uses threads. `SimplexStrategy::kDual` by default. HiGHS's
        /// `simplex_strategy`.
        static constexpr Setting<SimplexStrategy> kStrategy{"simplex_strategy"};
        /// How the simplex method scales the model. `SimplexScaling::kEquilibration` by default. HiGHS's
        /// `simplex_scale_strategy`.
        static constexpr Setting<SimplexScaling> kScaling{"simplex_scale_strategy"};
        /// The edge weights of the dual simplex method. `EdgeWeight::kChoose` by default. HiGHS's
        /// `simplex_dual_edge_weight_strategy`.
        static constexpr Setting<EdgeWeight> kDualEdgeWeight{"simplex_dual_edge_weight_strategy"};
        /// The edge weights of the primal simplex method. `EdgeWeight::kChoose` by default. HiGHS's
        /// `simplex_primal_edge_weight_strategy`.
        static constexpr Setting<EdgeWeight> kPrimalEdgeWeight{"simplex_primal_edge_weight_strategy"};
        /// How many iterations the simplex method may take on a continuous model; a run that reaches it ends
        /// `Stopped` with `StopReason::kIterationLimit`. The relaxations of the tree search do not count against it.
        /// At least 0; no limit by default. HiGHS's `simplex_iteration_limit`.
        static constexpr Setting<Limit<std::int32_t>> kIterationLimit{"simplex_iteration_limit"};
        /// How many updates of its factorisation the simplex method makes before it factorises anew. From 0 to
        /// 2147483647; 5000 by default. HiGHS's `simplex_update_limit`.
        static constexpr Setting<std::int32_t> kUpdateLimit{"simplex_update_limit"};
        /// The least concurrency of a parallel dual simplex method, `kDualParallelSingleIteration` or
        /// `kDualParallelMultipleIterations`. From 1 to 8; 1 by default. HiGHS's `simplex_min_concurrency`.
        static constexpr Setting<std::int32_t> kMinConcurrency{"simplex_min_concurrency"};
        /// The greatest concurrency of a parallel dual simplex method, `kDualParallelSingleIteration` or
        /// `kDualParallelMultipleIterations`. From 1 to 8; 8 by default. HiGHS's `simplex_max_concurrency`.
        static constexpr Setting<std::int32_t> kMaxConcurrency{"simplex_max_concurrency"};
        /// Whether the simplex method, starting from no basis, solves the dual of the model instead: `kOn` always,
        /// `kChoose` where the model has ten times as many rows as columns or more. `OnOffChoose::kOff` by default.
        /// HiGHS's `simplex_dualize_strategy`, which takes the choice as the code `-1`, `0` or `1`.
        static constexpr Setting<OnOffChoose, OnOffChooseAsCode> kDualize{"simplex_dualize_strategy"};
        /// Whether the simplex method, starting from no basis, permutes the columns of the model first: `kChoose`
        /// and `kOn` do the same. `OnOffChoose::kOff` by default. HiGHS's `simplex_permute_strategy`, which takes the
        /// choice as the code `-1`, `0` or `1`.
        static constexpr Setting<OnOffChoose, OnOffChooseAsCode> kPermute{"simplex_permute_strategy"};
        /// How the simplex method computes the row of its pivot. `SimplexPricing::kRowSwitchColumnSwitch` by default.
        /// HiGHS's `simplex_price_strategy`.
        static constexpr Setting<SimplexPricing> kPricing{"simplex_price_strategy"};
        /// What the simplex method does with the point of a scaled model. `SimplexUnscaledSolution::kRefine` by
        /// default. HiGHS's `simplex_unscaled_solution_strategy`.
        static constexpr Setting<SimplexUnscaledSolution> kUnscaledSolution{"simplex_unscaled_solution_strategy"};
        /// The exponent of the largest power of two by which scaling may multiply a row or a column of the matrix.
        /// From 0 to 30; 20 by default. HiGHS's `allowed_matrix_scale_factor`.
        static constexpr Setting<std::int32_t> kMatrixScaleExponentLimit{"allowed_matrix_scale_factor"};
        /// How many times the dual simplex method may clean up after removing its perturbation of the costs before
        /// it takes its point as optimal. From 0 to 2147483647; 1 by default. HiGHS's
        /// `max_dual_simplex_cleanup_level`.
        static constexpr Setting<std::int32_t> kDualCleanupLevelLimit{"max_dual_simplex_cleanup_level"};
        /// How many times the first phase of the dual simplex method may clean up. From 0 to 2147483647; 2 by
        /// default. HiGHS's `max_dual_simplex_phase1_cleanup_level`.
        static constexpr Setting<std::int32_t> kDualPhase1CleanupLevelLimit{"max_dual_simplex_phase1_cleanup_level"};
        /// Whether the simplex method skips a new factorisation where its reason to rebuild asks none, unless the
        /// error of a test solve passes `kRefactorErrorTolerance`. `true` by default. HiGHS's
        /// `no_unnecessary_rebuild_refactor`.
        static constexpr Setting<bool> kAvoidUnnecessaryRefactor{"no_unnecessary_rebuild_refactor"};
        /// The error of a test solve above which a skipped factorisation is made after all; at 0 or below no test is
        /// made and none is. Any number from minus to plus infinity; `1e-8` by default. HiGHS's
        /// `rebuild_refactor_solution_error_tolerance`.
        static constexpr Setting<double> kRefactorErrorTolerance{"rebuild_refactor_solution_error_tolerance"};
        /// The measure of the errors of the steepest edge weights of the dual simplex method above which, under
        /// `EdgeWeight::kChoose`, it switches to Devex. From 1 to infinity; 10 by default. HiGHS's
        /// `dual_steepest_edge_weight_log_error_threshold`.
        static constexpr Setting<double> kDevexSwitchErrorThreshold{"dual_steepest_edge_weight_log_error_threshold"};
        /// The multiplier of the dual simplex method's perturbation of the costs; 0 perturbs nothing. From 0 to
        /// infinity; 1 by default. HiGHS's `dual_simplex_cost_perturbation_multiplier`.
        static constexpr Setting<double> kDualCostPerturbation{"dual_simplex_cost_perturbation_multiplier"};
        /// The multiplier of the primal simplex method's perturbation of the bounds; 0 perturbs nothing. From 0 to
        /// infinity; 1 by default. HiGHS's `primal_simplex_bound_perturbation_multiplier`.
        static constexpr Setting<double> kPrimalBoundPerturbation{"primal_simplex_bound_perturbation_multiplier"};
        /// The growth of a pivot of the dual simplex method past which it judges the pivot unstable. From `1e-12` to
        /// infinity; `1e-9` by default. HiGHS's `dual_simplex_pivot_growth_tolerance`.
        static constexpr Setting<double> kDualPivotGrowthTolerance{"dual_simplex_pivot_growth_tolerance"};
        /// The threshold of the factorisation's pivoting: a pivot is taken only where it is at least this share of
        /// the largest candidate. From `8e-4` to `0.5`; `0.1` by default. HiGHS's `factor_pivot_threshold`.
        static constexpr Setting<double> kFactorPivotThreshold{"factor_pivot_threshold"};
        /// The size below which the factorisation takes a pivot as zero. From 0 to 1; `1e-10` by default. HiGHS's
        /// `factor_pivot_tolerance`.
        static constexpr Setting<double> kFactorPivotTolerance{"factor_pivot_tolerance"};
        /// Whether the dual simplex method checks if the model suits less-infeasible steepest edge pricing. `true`
        /// by default. HiGHS's `less_infeasible_DSE_check`.
        static constexpr Setting<bool> kCheckLessInfeasibleDualSteepestEdge{"less_infeasible_DSE_check"};
        /// Whether the dual simplex method uses less-infeasible steepest edge pricing where the check finds the model
        /// suits it. `true` by default. HiGHS's `less_infeasible_DSE_choose_row`.
        static constexpr Setting<bool> kUseLessInfeasibleDualSteepestEdge{"less_infeasible_DSE_choose_row"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_SIMPLEX_H_64CD8264_5753_4203_8199_F2CC8D27350F
