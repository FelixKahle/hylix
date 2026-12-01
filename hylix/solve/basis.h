// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A basis a continuous model's simplex method can start from: `Basis`, a status per variable and per constraint,
/// owned and by id; the status, `BasisStatus`; one element of a basis, `BasisEntry<H>`, and the walk of one side of
/// it, `BasisEntries<H>` with its reader and iterator; and why a model refuses a basis, `BasisPart` and `BasisBreach`.
///
/// A basis is taken from a model, `Model::current_basis`, and holds, beside the statuses, the ids of the variables
/// and constraints in the order they stood when it was taken. It is the caller's own: no edit or solve changes it,
/// and its statuses may be changed. A model takes it back, `Model::set_basis`, only where its variables and
/// constraints are those and stand so: a basis kept from before a variable or a constraint was added or removed, or
/// taken of another model, is data the model does not match, and is refused, in every build.
///
/// The file uses `variable.h`, `typed_index.h`, `printing.h`, `attributes.h` and `id_table.h` of the library,
/// `handle.h` and `position_iterator.h` of the collections, and Abseil's checks, printing and hashing. The model uses
/// it; `hylix.h` names it.

#ifndef HYLIX_SOLVE_BASIS_H_BDFDFD14_65F2_4901_A5F9_605411454371
#define HYLIX_SOLVE_BASIS_H_BDFDFD14_65F2_4901_A5F9_605411454371

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/collection/handle.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/id_table.h"

namespace hylix
{
    class Model;

    /// Where a variable or a constraint stands in a basis: basic, or nonbasic at one of its bounds. It prints as its
    /// words.
    ///
    /// A nonbasic status need not agree with the bounds: HiGHS settles one that names a bound the element does not
    /// have, and one that names none, `kNonbasic`, when the run starts.
    enum class BasisStatus : std::uint8_t
    {
        /// Nonbasic at its lower bound, or fixed: `at lower`.
        kAtLower,
        /// Basic: `basic`.
        kBasic,
        /// Nonbasic at its upper bound: `at upper`.
        kAtUpper,
        /// Nonbasic, free, at zero: `free at zero`.
        kFreeAtZero,
        /// Nonbasic at no bound said: `nonbasic`.
        kNonbasic,
    };

    /// Whether `status` is one of the enumerators of `BasisStatus`. Total.
    ///
    /// @param status The status.
    /// @return `true` for an enumerator.
    [[nodiscard]] constexpr bool is_enumerator(const BasisStatus status)
    {
        return static_cast<std::uint8_t>(status) <= static_cast<std::uint8_t>(BasisStatus::kNonbasic);
    }

    /// Prints the status as its words: `at lower`, `basic`; a value that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param status The status to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const BasisStatus status)
    {
        switch (status)
        {
        case BasisStatus::kAtLower:
            sink.Append("at lower");
            return;
        case BasisStatus::kBasic:
            sink.Append("basic");
            return;
        case BasisStatus::kAtUpper:
            sink.Append("at upper");
            return;
        case BasisStatus::kFreeAtZero:
            sink.Append("free at zero");
            return;
        case BasisStatus::kNonbasic:
            sink.Append("nonbasic");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(status)));
    }

    /// Writes the text `AbslStringify` writes, `at lower`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param status The status to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const BasisStatus status)
    {
        return stream << absl::StrCat(status);
    }

    /// Which side of a basis a model refuses. It prints as its word.
    enum class BasisPart
    {
        /// The variables: `variables`.
        kVariables,
        /// The constraints: `constraints`.
        kConstraints,
    };

    /// Prints the part as its word: `variables`, `constraints`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param part The part to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const BasisPart part)
    {
        switch (part)
        {
        case BasisPart::kVariables:
            sink.Append("variables");
            return;
        case BasisPart::kConstraints:
            sink.Append("constraints");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(part)));
    }

    /// Writes the text `AbslStringify` writes, `variables`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param part The part to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const BasisPart part)
    {
        return stream << absl::StrCat(part);
    }

    /// Why a model refuses a basis: the side whose elements do not stand where they stood when the basis was taken,
    /// and a sentence that gives the offending values. Plain data; it prints as its sentence.
    struct BasisBreach
    {
        /// The side that does not match.
        BasisPart part;
        /// What is wrong, with the counts and the first id that differs: `the basis holds 4 variables, where the
        /// model holds 5: variable 6 has no status` where the counts differ, and `the basis holds 4 variables, as the
        /// model does, but not the same ones: variable 3 is not the model's` where they agree.
        std::string text;

        /// Whether two breaches are of one side, with one text.
        friend bool operator==(const BasisBreach&, const BasisBreach&) = default;

        /// Hashes the members `operator==` compares.
        ///
        /// @tparam State The state of the hash.
        /// @param state The state of the hash.
        /// @param breach The breach to hash.
        /// @return The state with the breach combined into it.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const BasisBreach& breach)
        {
            return State::combine(std::move(state), breach.part, breach.text);
        }

        /// Prints the breach as its sentence.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param breach The breach to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const BasisBreach& breach)
        {
            sink.Append(breach.text);
        }

        /// Writes the sentence `AbslStringify` writes into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param breach The breach to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const BasisBreach& breach)
        {
            return stream << absl::StrCat(breach);
        }
    };

    /// One element of a side of a basis: its handle and its status. Plain data.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    template<typename H>
        requires(Handle<H>)
    struct BasisEntry
    {
        /// The variable or the constraint.
        H handle;
        /// Its status.
        BasisStatus status;
    };

    /// The reader of a walk of a side of a basis: the handle and the status at each place. Copyable, four words.
    ///
    /// @tparam H The type of the handle.
    /// @invariant It views two arrays of one length of a basis, which it does not own; the basis must stay alive and
    ///     unchanged in its elements while the reader is read.
    template<typename H>
        requires(Handle<H>)
    class BasisEntryReader
    {
    public:
        /// The reader of no element.
        constexpr BasisEntryReader() = default;

        /// The reader of `ids` and `statuses`, by place.
        ///
        /// @param ids The id at each place.
        /// @param statuses The status at each place.
        /// @pre `ids` and `statuses` are of one length.
        constexpr BasisEntryReader(const std::span<const IdOf<H>> ids, const std::span<const BasisStatus> statuses)
            : ids_(ids)
            , statuses_(statuses)
        {
            DCHECK(ids.size() == statuses.size()) << "called `BasisEntryReader::BasisEntryReader` with " << ids.size()
                                                  << " ids and " << statuses.size() << " statuses";
        }

        /// The element at `place`.
        ///
        /// @param place The place, from 0.
        /// @return Its handle and its status.
        /// @pre `place` is below the number of elements.
        [[nodiscard]] constexpr BasisEntry<H> read(const std::size_t place) const
        {
            DCHECK(place < ids_.size() && place < statuses_.size())
                << "called `BasisEntryReader::read` at place " << place << ", past the " << ids_.size() << " elements";

            return BasisEntry<H>{
                .handle = H(ids_[place]),
                .status = statuses_[place],
            };
        }

    private:
        /// The id at each place.
        std::span<const IdOf<H>> ids_;
        /// The status at each place.
        std::span<const BasisStatus> statuses_;
    };

    /// The iterator of a walk of a side of a basis.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(Handle<H>)
    using BasisEntriesIterator = PositionIterator<BasisEntryReader<H>>;

    /// One side of a basis, its variables or its constraints, with their statuses, in the order they stood in HiGHS
    /// when the basis was taken.
    ///
    /// A random-access, sized and borrowed view: its iterators hold the spans they read, not the view. It is valid
    /// while the basis it views is alive. A default one is empty. Copyable.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    /// @invariant It views two arrays of one length of a basis, which it does not own; the basis must stay alive while
    ///     the view or an iterator of it is read.
    template<typename H>
        requires(Handle<H>)
    class BasisEntries : public std::ranges::view_interface<BasisEntries<H>>
    {
    public:
        /// The view of no element.
        constexpr BasisEntries() = default;

        /// The view of `ids` and `statuses`, by place.
        ///
        /// @param ids The id at each place.
        /// @param statuses The status at each place.
        /// @pre `ids` and `statuses` are of one length.
        constexpr BasisEntries(const std::span<const IdOf<H>> ids, const std::span<const BasisStatus> statuses)
            : ids_(ids)
            , statuses_(statuses)
        {
            DCHECK(ids.size() == statuses.size()) << "called `BasisEntries::BasisEntries` with " << ids.size()
                                                  << " ids and " << statuses.size() << " statuses";
        }

        /// The number of elements.
        ///
        /// @return The number of ids.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return ids_.size();
        }

        /// The iterator at the first element.
        ///
        /// @return The iterator at place 0.
        [[nodiscard]] constexpr BasisEntriesIterator<H> begin() const
        {
            return BasisEntriesIterator<H>(BasisEntryReader<H>(ids_, statuses_), 0);
        }

        /// The iterator past the last element.
        ///
        /// @return The iterator at the number of elements.
        [[nodiscard]] constexpr BasisEntriesIterator<H> end() const
        {
            return BasisEntriesIterator<H>(BasisEntryReader<H>(ids_, statuses_), ids_.size());
        }

    private:
        /// The id at each place.
        std::span<const IdOf<H>> ids_;
        /// The status at each place.
        std::span<const BasisStatus> statuses_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A view of a side of a basis is a borrowed range: its iterators hold the spans they read, not the view.
    template<typename H>
        requires(hylix::Handle<H>)
    inline constexpr bool enable_borrowed_range<hylix::BasisEntries<H>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<BasisEntries<Variable>> &&
                  std::ranges::sized_range<BasisEntries<Variable>> &&
                  std::ranges::borrowed_range<BasisEntries<Variable>>);
    static_assert(std::ranges::random_access_range<BasisEntries<ConstraintId>> &&
                  std::ranges::sized_range<BasisEntries<ConstraintId>> &&
                  std::ranges::borrowed_range<BasisEntries<ConstraintId>>);

    /// A status for each variable and each constraint of a continuous model, by id, owned: a basis the simplex
    /// method can start from, `Model::set_basis`.
    ///
    /// Taken from a model by `Model::current_basis`, it holds, beside the statuses, the ids of the elements in the
    /// order they stood: a model takes it back only where its elements are those and stand so. Its statuses may be
    /// changed; its elements may not. It is the caller's own: no edit, removal or solve of the model changes it. A
    /// read or a write by id is `O(log n)` for the `n` elements of its kind. Copyable and movable.
    ///
    class Basis
    {
    public:
        /// Whether it holds a status for `variable`: the variable was live when the basis was taken. Total.
        ///
        /// @param variable The variable.
        /// @return `true` where it holds one.
        [[nodiscard]] bool has_status(const Variable variable) const
        {
            return variables_.holds(variable.id());
        }

        /// Whether it holds a status for `constraint`: the constraint was live when the basis was taken. Total.
        ///
        /// @param constraint The constraint.
        /// @return `true` where it holds one.
        [[nodiscard]] bool has_status(const ConstraintId constraint) const
        {
            return constraints_.holds(constraint);
        }

        /// The status of `variable`.
        ///
        /// @param variable The variable.
        /// @return Its status.
        /// @pre It holds a status for `variable`.
        [[nodiscard]] BasisStatus operator[](const Variable variable) const
        {
            DCHECK(has_status(variable)) << "called `Basis::operator[]` with " << variable
                                         << ", which the basis holds no status for";

            return variables_[variable.id()];
        }

        /// The status of `constraint`.
        ///
        /// @param constraint The constraint.
        /// @return Its status.
        /// @pre It holds a status for `constraint`.
        [[nodiscard]] BasisStatus operator[](const ConstraintId constraint) const
        {
            DCHECK(has_status(constraint))
                << "called `Basis::operator[]` with " << constraint << ", which the basis holds no status for";

            return constraints_[constraint];
        }

        /// Sets the status of `variable`. `O(log n)`.
        ///
        /// @param variable The variable.
        /// @param status Its new status.
        /// @pre It holds a status for `variable`.
        /// @pre `status` is an enumerator of `BasisStatus`.
        void set(const Variable variable, const BasisStatus status)
        {
            DCHECK(has_status(variable)) << "called `Basis::set` with " << variable
                                         << ", which the basis holds no status for";
            DCHECK(is_enumerator(status)) << "called `Basis::set` with the status " << status << " for " << variable
                                          << ", which is no enumerator";

            variables_[variable.id()] = status;
        }

        /// Sets the status of `constraint`. `O(log n)`.
        ///
        /// @param constraint The constraint.
        /// @param status Its new status.
        /// @pre It holds a status for `constraint`.
        /// @pre `status` is an enumerator of `BasisStatus`.
        void set(const ConstraintId constraint, const BasisStatus status)
        {
            DCHECK(has_status(constraint))
                << "called `Basis::set` with " << constraint << ", which the basis holds no status for";
            DCHECK(is_enumerator(status)) << "called `Basis::set` with the status " << status << " for " << constraint
                                          << ", which is no enumerator";

            constraints_[constraint] = status;
        }

        /// The variables and their statuses, in the order they stood in HiGHS when the basis was taken.
        ///
        /// @return A view, valid while the basis is alive.
        [[nodiscard]] BasisEntries<Variable> variables() const HYLIX_LIFETIME_BOUND
        {
            return BasisEntries<Variable>(variables_.ids(), variables_.values());
        }

        /// The constraints and their statuses, in the order they stood in HiGHS when the basis was taken.
        ///
        /// @return A view, valid while the basis is alive.
        [[nodiscard]] BasisEntries<ConstraintId> constraints() const HYLIX_LIFETIME_BOUND
        {
            return BasisEntries<ConstraintId>(constraints_.ids(), constraints_.values());
        }

    private:
        // A model makes a basis of what HiGHS holds, and reads one back to hand it to HiGHS.
        friend class Model;

        /// The basis of `variables` and `constraints`.
        ///
        /// @param variables The status of each variable, by id.
        /// @param constraints The status of each constraint, by id.
        Basis(IdTable<VariableId, BasisStatus> variables, IdTable<ConstraintId, BasisStatus> constraints)
            : variables_(std::move(variables))
            , constraints_(std::move(constraints))
        {
        }

        /// The side of the variables.
        IdTable<VariableId, BasisStatus> variables_;
        /// The side of the constraints.
        IdTable<ConstraintId, BasisStatus> constraints_;
    };
} // namespace hylix

/// `std::format` prints a status as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::BasisStatus>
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

    /// Writes the words of the status into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param status The status to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::BasisStatus status,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(status), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a breach as its sentence, and takes the specification of a string.
template<>
struct std::formatter<hylix::BasisBreach>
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

    /// Writes the sentence of the breach into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param breach The breach to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::BasisBreach& breach,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(breach), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a part as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::BasisPart>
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

    /// Writes the word of the part into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param part The part to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::BasisPart part, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(part), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a breach as `AbslHashValue` does.
template<>
struct std::hash<hylix::BasisBreach>
{
    /// The hash of `breach`.
    ///
    /// @param breach The breach to hash.
    /// @return The hash `absl::Hash` gives the breach.
    [[nodiscard]] std::size_t operator()(const hylix::BasisBreach& breach) const
    {
        return absl::Hash<hylix::BasisBreach>{}(breach);
    }
};

namespace hylix
{
    static_assert(std::formattable<BasisStatus, char> && std::formattable<BasisBreach, char> &&
                  std::formattable<BasisPart, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_BASIS_H_BDFDFD14_65F2_4901_A5F9_605411454371
