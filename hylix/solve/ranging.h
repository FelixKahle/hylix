// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// How far the numbers of a continuous model move before its optimal basis changes: `Ranging`, owned and by id; what
/// enters or leaves the basis, `BasisElement`; one end of a range, `RangingEnd`, and its two ends, `RangingInterval`;
/// the ranging of a variable, `VariableRanging`, and of a constraint, `ConstraintRanging`, and the one of a handle,
/// `RangingOf<H>`; and the walk of one side of a ranging, `RangingEntries<H>` with its element, its reader and its
/// iterator.
///
/// A ranging is made by a model, `Model::ranging`, which copies what HiGHS computes into it, so nothing of HiGHS's
/// is viewed and nothing ends a ranging but its own end. It holds, beside the records, the ids of the variables and
/// constraints live when it was made, and no record of HiGHS's sentinels: an end HiGHS marks by an infinity is
/// absent, and no element, HiGHS's -1, is absent too.
///
/// The file uses `variable.h`, `typed_index.h` and `attributes.h` of the library, `handle.h` and `position_iterator.h`
/// of the collections, and Abseil's checks. The model uses it; `hylix.h` names it.

#ifndef HYLIX_SOLVE_RANGING_H_621D9549_AE42_4E2D_8F7D_AF5736CA13D0
#define HYLIX_SOLVE_RANGING_H_621D9549_AE42_4E2D_8F7D_AF5736CA13D0

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "absl/log/check.h"

#include "hylix/collection/handle.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/element_handle.h"
#include "hylix/solve/id_table.h"

namespace hylix
{
    class Model;

    /// What enters or leaves the basis: a variable or a constraint, by id.
    using BasisElement = std::variant<VariableId, ConstraintId>;

    /// One end of the range of a number: how far it moves before the basis changes, the objective there, and what
    /// enters and leaves the basis at that end. Plain data.
    struct RangingEnd
    {
        /// The value of the number at this end.
        double value;
        /// The objective where the number has that value, its constant included.
        double objective;
        /// What enters the basis at this end; absent where nothing does, as `RangingInterval` says when.
        std::optional<BasisElement> entering;
        /// What leaves the basis at this end; absent where nothing does, as `RangingInterval` says when.
        std::optional<BasisElement> leaving;
    };

    /// The two ends of the range of a number: down and up. Plain data.
    ///
    /// An end names what enters and what leaves the basis where the number reaches it. A nonbasic element names
    /// itself as both at an end that is its other bound, which it moves to with no other change of the basis. An end
    /// that names nothing is one of three, read from HiGHS's `HighsRanging.cpp`: a cost of a nonbasic variable in no
    /// row, which enters with nothing to leave; the value of a basic element that no nonbasic element can push that
    /// way, whose end is the value it stands at, with the objective as it is: it cannot move that way without the
    /// basis changing at once; and the value of a basic element that moves that way with nothing to stop it but its
    /// own bound, whose end is that bound, with the objective as it is. A value of zero is given as `0`, never `-0`.
    struct RangingInterval
    {
        /// The end below the number; absent where the number falls without limit and the basis stays.
        std::optional<RangingEnd> down;
        /// The end above the number; absent where the number rises without limit and the basis stays.
        std::optional<RangingEnd> up;
    };

    /// The ranging of a variable: of its cost, and of the value it stands at. Plain data.
    struct VariableRanging
    {
        /// How far its cost in the objective moves, in the model's own sense, before the basis changes.
        RangingInterval cost;
        /// How far the value it stands at moves before the basis changes: for a nonbasic variable, the bound it
        /// stands at, moved; for a basic one, its value, pushed by the nonbasic element that would enter.
        RangingInterval bound;
    };

    /// The ranging of a constraint: of the value its row stands at. Plain data.
    struct ConstraintRanging
    {
        /// How far the value its row stands at moves before the basis changes: for a constraint at a bound, that
        /// bound, moved; for a basic one, the row's value, pushed by the nonbasic element that would enter.
        RangingInterval bound;
    };

    /// What a ranging holds per element of the handle `H`: `VariableRanging` for a `Variable`, `ConstraintRanging`
    /// for a `ConstraintId`.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(ElementHandle<H>)
    using RangingOf = std::conditional_t<std::same_as<H, Variable>, VariableRanging, ConstraintRanging>;

    /// One element of a side of a ranging: its handle and its record. Plain data.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    template<typename H>
        requires(ElementHandle<H>)
    struct RangingEntry
    {
        /// The variable or the constraint.
        H handle;
        /// Its ranging.
        RangingOf<H> ranging;
    };

    /// The reader of a walk of a side of a ranging: the handle and the record at each place. Copyable, four words.
    ///
    /// @tparam H The type of the handle.
    /// @invariant It views two arrays of one length of a ranging, which it does not own; the ranging must stay alive
    ///     while the reader is read.
    template<typename H>
        requires(ElementHandle<H>)
    class RangingEntryReader
    {
    public:
        /// The reader of no element.
        constexpr RangingEntryReader() = default;

        /// The reader of `ids` and `records`, by place.
        ///
        /// @param ids The id at each place.
        /// @param records The record at each place.
        /// @pre `ids` and `records` are of one length.
        constexpr RangingEntryReader(const std::span<const IdOf<H>> ids, const std::span<const RangingOf<H>> records)
            : ids_(ids)
            , records_(records)
        {
            DCHECK(ids.size() == records.size()) << "called `RangingEntryReader::RangingEntryReader` with "
                                                 << ids.size() << " ids and " << records.size() << " records";
        }

        /// The element at `place`.
        ///
        /// @param place The place, from 0.
        /// @return Its handle and its record.
        /// @pre `place` is below the number of elements.
        [[nodiscard]] constexpr RangingEntry<H> read(const std::size_t place) const
        {
            DCHECK(place < ids_.size() && place < records_.size())
                << "called `RangingEntryReader::read` at place " << place << ", past the " << ids_.size()
                << " elements";

            return RangingEntry<H>{
                .handle = H(ids_[place]),
                .ranging = records_[place],
            };
        }

    private:
        /// The id at each place.
        std::span<const IdOf<H>> ids_;
        /// The record at each place.
        std::span<const RangingOf<H>> records_;
    };

    /// The iterator of a walk of a side of a ranging.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(ElementHandle<H>)
    using RangingEntriesIterator = PositionIterator<RangingEntryReader<H>>;

    /// One side of a ranging, its variables or its constraints, with their records, in the order they stood in HiGHS
    /// when the ranging was made.
    ///
    /// A random-access, sized and borrowed view: its iterators hold the spans they read, not the view. It is valid
    /// while the ranging it views is alive. A default one is empty. Copyable.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    /// @invariant It views two arrays of one length of a ranging, which it does not own; the ranging must stay alive
    ///     while the view or an iterator of it is read.
    template<typename H>
        requires(ElementHandle<H>)
    class RangingEntries : public std::ranges::view_interface<RangingEntries<H>>
    {
    public:
        /// The view of no element.
        constexpr RangingEntries() = default;

        /// The view of `ids` and `records`, by place.
        ///
        /// @param ids The id at each place.
        /// @param records The record at each place.
        /// @pre `ids` and `records` are of one length.
        constexpr RangingEntries(const std::span<const IdOf<H>> ids, const std::span<const RangingOf<H>> records)
            : ids_(ids)
            , records_(records)
        {
            DCHECK(ids.size() == records.size()) << "called `RangingEntries::RangingEntries` with " << ids.size()
                                                 << " ids and " << records.size() << " records";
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
        [[nodiscard]] constexpr RangingEntriesIterator<H> begin() const
        {
            return RangingEntriesIterator<H>(RangingEntryReader<H>(ids_, records_), 0);
        }

        /// The iterator past the last element.
        ///
        /// @return The iterator at the number of elements.
        [[nodiscard]] constexpr RangingEntriesIterator<H> end() const
        {
            return RangingEntriesIterator<H>(RangingEntryReader<H>(ids_, records_), ids_.size());
        }

    private:
        /// The id at each place.
        std::span<const IdOf<H>> ids_;
        /// The record at each place.
        std::span<const RangingOf<H>> records_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A view of a side of a ranging is a borrowed range: its iterators hold the spans they read, not the view.
    template<typename H>
        requires(hylix::ElementHandle<H>)
    inline constexpr bool enable_borrowed_range<hylix::RangingEntries<H>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<RangingEntries<Variable>> &&
                  std::ranges::sized_range<RangingEntries<Variable>> &&
                  std::ranges::borrowed_range<RangingEntries<Variable>>);
    static_assert(std::ranges::random_access_range<RangingEntries<ConstraintId>> &&
                  std::ranges::sized_range<RangingEntries<ConstraintId>> &&
                  std::ranges::borrowed_range<RangingEntries<ConstraintId>>);

    /// How far each cost and each bound of a continuous model moves before the optimal basis of its last solve
    /// changes, owned and by id: for each variable the ranging of its cost and of the value it stands at, and for
    /// each constraint the ranging of the value its row stands at.
    ///
    /// Made by `Model::ranging`, it holds, beside the records, the ids of the elements live when it was made, in the
    /// order they stood. An element removed after keeps its record here; one added after, or removed before, has
    /// none. It is the caller's own: no edit, removal or solve of the model changes it. A read by id is `O(log n)`
    /// for the `n` elements of its kind. Copyable and movable.
    class Ranging
    {
    public:
        /// Whether it holds a record for `variable`: the variable was live when the ranging was made. Total.
        ///
        /// @param variable The variable.
        /// @return `true` where it holds one.
        [[nodiscard]] bool has_ranging(const Variable variable) const
        {
            return variables_.holds(variable.id());
        }

        /// Whether it holds a record for `constraint`: the constraint was live when the ranging was made. Total.
        ///
        /// @param constraint The constraint.
        /// @return `true` where it holds one.
        [[nodiscard]] bool has_ranging(const ConstraintId constraint) const
        {
            return constraints_.holds(constraint);
        }

        /// The ranging of `variable`: of its cost and of the value it stands at.
        ///
        /// @param variable The variable.
        /// @return Its record, valid while the ranging is alive.
        /// @pre It holds a record for `variable`.
        [[nodiscard]] const VariableRanging& operator[](const Variable variable) const HYLIX_LIFETIME_BOUND
        {
            DCHECK(has_ranging(variable))
                << "called `Ranging::operator[]` with " << variable << ", which the ranging holds no record for";

            return variables_[variable.id()];
        }

        /// The ranging of `constraint`: of the value its row stands at.
        ///
        /// @param constraint The constraint.
        /// @return Its record, valid while the ranging is alive.
        /// @pre It holds a record for `constraint`.
        [[nodiscard]] const ConstraintRanging& operator[](const ConstraintId constraint) const HYLIX_LIFETIME_BOUND
        {
            DCHECK(has_ranging(constraint))
                << "called `Ranging::operator[]` with " << constraint << ", which the ranging holds no record for";

            return constraints_[constraint];
        }

        /// The variables and their records, in the order they stood in HiGHS when the ranging was made.
        ///
        /// @return A view, valid while the ranging is alive.
        [[nodiscard]] RangingEntries<Variable> variables() const HYLIX_LIFETIME_BOUND
        {
            return RangingEntries<Variable>(variables_.ids(), variables_.values());
        }

        /// The constraints and their records, in the order they stood in HiGHS when the ranging was made.
        ///
        /// @return A view, valid while the ranging is alive.
        [[nodiscard]] RangingEntries<ConstraintId> constraints() const HYLIX_LIFETIME_BOUND
        {
            return RangingEntries<ConstraintId>(constraints_.ids(), constraints_.values());
        }

    private:
        // A model makes a ranging of what HiGHS computes.
        friend class Model;

        /// The ranging of `variables` and `constraints`.
        ///
        /// @param variables The record of each variable, by id.
        /// @param constraints The record of each constraint, by id.
        Ranging(IdTable<VariableId, VariableRanging> variables, IdTable<ConstraintId, ConstraintRanging> constraints)
            : variables_(std::move(variables))
            , constraints_(std::move(constraints))
        {
        }

        /// The side of the variables.
        IdTable<VariableId, VariableRanging> variables_;
        /// The side of the constraints.
        IdTable<ConstraintId, ConstraintRanging> constraints_;
    };
} // namespace hylix

#endif // HYLIX_SOLVE_RANGING_H_621D9549_AE42_4E2D_8F7D_AF5736CA13D0
