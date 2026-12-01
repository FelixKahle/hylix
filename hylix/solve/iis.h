// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Why a model has no feasible point, as HiGHS finds it: `Iis`, an infeasible subsystem of the model, owned and by
/// id; which bounds of a member are part of it, `IisBound`; one member, `IisMember<H>`; whether it is proved
/// irreducible, `IisReduction`; and why a search found none, `IisError`.
///
/// A subsystem is made by a model, `Model::compute_iis`, which copies what HiGHS finds into it, so nothing of HiGHS's
/// is viewed and nothing ends one but its own end. The enums print as their words, and the error as a sentence,
/// through `AbslStringify`, `std::formatter` and `operator<<`; all hash as their values.
///
/// The file uses `variable.h`, `typed_index.h`, `printing.h` and `attributes.h` of the library, `handle.h` of the
/// collections, and Abseil's checks and printing. The model uses it; `hylix.h` names it.

#ifndef HYLIX_SOLVE_IIS_H_64FF2219_55CF_46D0_B16F_10D8265F9748
#define HYLIX_SOLVE_IIS_H_64FF2219_55CF_46D0_B16F_10D8265F9748

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/collection/handle.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/element_handle.h"

namespace hylix
{
    class Model;

    /// Which bounds of a member are part of a subsystem. It prints as its word. A variable or a constraint none of
    /// whose bounds is part of a subsystem is no member of it.
    enum class IisBound : std::uint8_t
    {
        /// Its lower bound: `lower`.
        kLower,
        /// Its upper bound: `upper`.
        kUpper,
        /// Both its bounds: `both`.
        kBoth,
    };

    /// Prints the bound as its word: `lower`, `upper`, `both`; a value that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param bound The bound to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const IisBound bound)
    {
        switch (bound)
        {
        case IisBound::kLower:
            sink.Append("lower");
            return;
        case IisBound::kUpper:
            sink.Append("upper");
            return;
        case IisBound::kBoth:
            sink.Append("both");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(bound)));
    }

    /// Writes the text `AbslStringify` writes, `lower`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param bound The bound to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const IisBound bound)
    {
        return stream << absl::StrCat(bound);
    }

    /// How far a subsystem is proved: irreducible, or infeasible only. It prints as what it says.
    enum class IisReduction : std::uint8_t
    {
        /// Infeasible, and no member and no bound of it can be dropped and leave it infeasible: `irreducible`.
        kIrreducible,
        /// Infeasible, but not reduced: the strategy asked for no reduction, or the reduction's first solve, of the
        /// subsystem it starts from, ended on another status than infeasible or its time limit, and HiGHS gives that
        /// subsystem. It may hold members or bounds it does not need: `not reduced`.
        kNotReduced,
        /// Infeasible, but the reduction ran out of its time limit before it was done: it may hold members or bounds
        /// it does not need: `reduction stopped by its time limit`.
        kStoppedByTimeLimit,
    };

    /// Prints the reduction as what it says: `irreducible`, `not reduced`, `reduction stopped by its time limit`; a
    /// value that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param reduction The reduction to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const IisReduction reduction)
    {
        switch (reduction)
        {
        case IisReduction::kIrreducible:
            sink.Append("irreducible");
            return;
        case IisReduction::kNotReduced:
            sink.Append("not reduced");
            return;
        case IisReduction::kStoppedByTimeLimit:
            sink.Append("reduction stopped by its time limit");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(reduction)));
    }

    /// Writes the text `AbslStringify` writes, `irreducible`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param reduction The reduction to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const IisReduction reduction)
    {
        return stream << absl::StrCat(reduction);
    }

    /// Why a search for an infeasible subsystem found none, though the model was not found feasible. It prints as a
    /// sentence.
    enum class IisError : std::uint8_t
    {
        /// The search found nothing and HiGHS did not find the model feasible: under the empty strategy, where the
        /// light test finds nothing in a model with variables and constraints, whose feasibility that test does not
        /// settle; and for a mixed-integer model with no constraint, whose integrality HiGHS's search does not ask:
        /// `the strategy of the search found no infeasible subsystem`.
        kNoneFound,
        /// The search ran out of `IisSettings::kTimeLimit` before it found a subsystem: in the solve that finds whether
        /// the model is infeasible, or in a solve of its elastic form: `the search for an infeasible subsystem ran out
        /// of its time limit`.
        kTimeLimit,
        /// HiGHS found a subsystem but could not prove it infeasible, where its check of the subsystem, a solve of its
        /// continuous form, does not end infeasible; as for the subsystem of a mixed-integer model infeasible only by
        /// its integrality: `highs could not prove infeasible the subsystem it found`.
        kNotProven,
        /// HiGHS holds the model infeasible, but the elastic form of the search found it feasible, as for a
        /// mixed-integer model infeasible only by its integrality searched with `IisStrategy::kRelaxation`: `the
        /// search could not reproduce the infeasibility highs found in the model`.
        kNotReproduced,
        /// HiGHS could not settle whether the model is infeasible: the solve it makes past the light test to find out
        /// ended on another status than infeasible, optimal, unbounded or its time limit, as a node limit of a
        /// mixed-integer model does; or the solve of the elastic form failed for another reason than its time limit:
        /// `highs could not settle whether the model is infeasible`.
        kUnsettled,
        /// The strategy asks for `IisStrategy::kIrreducible` and the model holds a constraint with neither bound,
        /// which bounds nothing. HiGHS's reduction marks such a constraint dropped, and where its first solve stops
        /// early it hands back every constraint, the dropped ones among them, and stops at an assertion of its own;
        /// the library refuses the reduction before HiGHS is called: `highs cannot reduce a subsystem of a model that
        /// holds a constraint with no bound; remove the constraint`.
        kFreeConstraint,
        /// The model has an integer variable and the strategy asks for `IisStrategy::kIrreducible`, which HiGHS
        /// reduces on the continuous form, stopping at an assertion of its own where that form of the subsystem it
        /// reduces is feasible. The library refuses it before HiGHS is called, which is wider than HiGHS needs: a
        /// model whose relaxation is infeasible would reduce, but whether it is cannot be known without a solve:
        /// `highs cannot reduce a subsystem of a mixed-integer model`.
        kReductionOfMixedInteger,
    };

    /// Prints the error as a sentence: `the search for an infeasible subsystem ran out of its time limit`; a value
    /// that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param error The error to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const IisError error)
    {
        switch (error)
        {
        case IisError::kNoneFound:
            sink.Append("the strategy of the search found no infeasible subsystem");
            return;
        case IisError::kTimeLimit:
            sink.Append("the search for an infeasible subsystem ran out of its time limit");
            return;
        case IisError::kNotProven:
            sink.Append("highs could not prove infeasible the subsystem it found");
            return;
        case IisError::kNotReproduced:
            sink.Append("the search could not reproduce the infeasibility highs found in the model");
            return;
        case IisError::kUnsettled:
            sink.Append("highs could not settle whether the model is infeasible");
            return;
        case IisError::kFreeConstraint:
            sink.Append("highs cannot reduce a subsystem of a model that holds a constraint with no bound; remove the "
                        "constraint");
            return;
        case IisError::kReductionOfMixedInteger:
            sink.Append("highs cannot reduce a subsystem of a mixed-integer model");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(error)));
    }

    /// Writes the text `AbslStringify` writes, a sentence, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param error The error to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const IisError error)
    {
        return stream << absl::StrCat(error);
    }

    /// One member of a subsystem: its handle and which of its bounds are part of the subsystem. Plain data.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    template<typename H>
        requires(ElementHandle<H>)
    struct IisMember
    {
        /// The variable or the constraint.
        H handle;
        /// Which of its bounds are part of the subsystem.
        IisBound bound;
    };

    /// An infeasible subsystem of a model, owned and by id: constraints and variables, each with which of its bounds
    /// is part of it, that together have no feasible point; and how far that is proved.
    ///
    /// Made by `Model::compute_iis`, it names the elements live when it was made, each kind in the order of its ids.
    /// The subsystem is its constraints within the bounds named, over every variable of the model, each within the
    /// bounds named of it and free where it is no member. It is the caller's own: no edit, removal or
    /// solve of the model changes it. Copyable and movable.
    ///
    /// @invariant The ids of each kind increase.
    class Iis
    {
    public:
        /// How far the subsystem is proved: irreducible, or infeasible only.
        ///
        /// @return The reduction.
        [[nodiscard]] IisReduction reduction() const
        {
            return reduction_;
        }

        /// The variables of the subsystem, each with which of its bounds is part of it, in the order of their ids.
        ///
        /// @return A view, valid while the subsystem is alive.
        [[nodiscard]] std::span<const IisMember<Variable>> variables() const HYLIX_LIFETIME_BOUND
        {
            return variables_;
        }

        /// The constraints of the subsystem, each with which of its bounds is part of it, in the order of their ids.
        ///
        /// @return A view, valid while the subsystem is alive.
        [[nodiscard]] std::span<const IisMember<ConstraintId>> constraints() const HYLIX_LIFETIME_BOUND
        {
            return constraints_;
        }

        /// Which bounds of `variable` are part of the subsystem. Total; `O(log n)` for its `n` variables.
        ///
        /// @param variable The variable.
        /// @return Its bounds in the subsystem; absent where it is no member.
        [[nodiscard]] std::optional<IisBound> bound(const Variable variable) const
        {
            return bound_in(std::span<const IisMember<Variable>>(variables_), variable.id());
        }

        /// Which bounds of `constraint` are part of the subsystem. Total; `O(log n)` for its `n` constraints.
        ///
        /// @param constraint The constraint.
        /// @return Its bounds in the subsystem; absent where it is no member.
        [[nodiscard]] std::optional<IisBound> bound(const ConstraintId constraint) const
        {
            return bound_in(std::span<const IisMember<ConstraintId>>(constraints_), constraint);
        }

    private:
        // A model makes a subsystem of what HiGHS finds.
        friend class Model;

        /// The subsystem of `variables` and `constraints`, proved as `reduction` says.
        ///
        /// @param reduction How far it is proved.
        /// @param variables Its variables.
        /// @param constraints Its constraints.
        /// @pre The ids of `variables` increase.
        /// @pre The ids of `constraints` increase.
        Iis(const IisReduction reduction, std::vector<IisMember<Variable>> variables,
            std::vector<IisMember<ConstraintId>> constraints)
            : reduction_(reduction)
            , variables_(std::move(variables))
            , constraints_(std::move(constraints))
        {
            DCHECK(first_out_of_order<Variable>(variables_) == variables_.size())
                << "called `Iis::Iis` with variables whose ids do not increase: "
                << variables_[first_out_of_order<Variable>(variables_)].handle << " stands after "
                << variables_[first_out_of_order<Variable>(variables_) - 1].handle;
            DCHECK(first_out_of_order<ConstraintId>(constraints_) == constraints_.size())
                << "called `Iis::Iis` with constraints whose ids do not increase: "
                << constraints_[first_out_of_order<ConstraintId>(constraints_)].handle << " stands after "
                << constraints_[first_out_of_order<ConstraintId>(constraints_) - 1].handle;
        }

        /// The place of the first member whose id does not exceed the one before it; the count of members where
        /// each does.
        ///
        /// @tparam H The type of the handle.
        /// @param members The members.
        /// @return The place.
        template<typename H>
            requires(ElementHandle<H>)
        [[nodiscard]] static std::size_t first_out_of_order(const std::span<const IisMember<H>> members)
        {
            const auto found = std::ranges::adjacent_find(members, std::ranges::greater_equal{}, &id_of_member<H>);
            // Exact: an iterator found in a range lies at or after its start.
            const auto place = static_cast<std::size_t>(found - members.begin());
            return place == members.size() ? place : place + 1;
        }

        /// The id of `member`.
        ///
        /// @tparam H The type of the handle.
        /// @param member The member.
        /// @return The id of its handle.
        template<typename H>
            requires(ElementHandle<H>)
        [[nodiscard]] static IdOf<H> id_of_member(const IisMember<H>& member)
        {
            return id_of(member.handle);
        }

        /// The bounds of the member of the id `id` among `members`, whose ids increase. `O(log n)`.
        ///
        /// @tparam H The type of the handle.
        /// @param members The members.
        /// @param id The id.
        /// @return Its bounds; absent where no member has the id.
        template<typename H>
            requires(ElementHandle<H>)
        [[nodiscard]] static std::optional<IisBound> bound_in(const std::span<const IisMember<H>> members,
                                                              const IdOf<H> id)
        {
            const auto found = std::ranges::lower_bound(members, id, std::ranges::less{}, &id_of_member<H>);
            if (found == members.end() || id_of(found->handle) != id)
            {
                return std::nullopt;
            }
            return found->bound;
        }

        /// How far the subsystem is proved.
        IisReduction reduction_;
        /// Its variables, by increasing id.
        std::vector<IisMember<Variable>> variables_;
        /// Its constraints, by increasing id.
        std::vector<IisMember<ConstraintId>> constraints_;
    };
} // namespace hylix

/// `std::format` prints a bound as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::IisBound>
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

    /// Writes the word of the bound into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param bound The bound to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::IisBound bound, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(bound), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a reduction as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::IisReduction>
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

    /// Writes what the reduction says into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param reduction The reduction to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::IisReduction reduction,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(reduction), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints an error as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::IisError>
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
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::IisError error, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(error), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<IisBound, char> && std::formattable<IisReduction, char> &&
                  std::formattable<IisError, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_IIS_H_64FF2219_55CF_46D0_B16F_10D8265F9748
